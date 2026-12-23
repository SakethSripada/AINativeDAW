#include "Transport.h"

namespace daw
{
/** Listens to one measurer. Tracktion owns measurers and may delete them first, for example
    when a track goes or playback is rebuilt, so they are only held weakly. */
struct Transport::Meter
{
    ~Meter()                                    { detach(); }

    void attach (te::LevelMeasurer& m)
    {
        if (measurer.get() == &m) return;
        detach();
        measurer = &m;
        client.reset();
        m.addClient (client);
    }

    void detach()
    {
        if (measurer != nullptr) measurer->removeClient (client);
        measurer = nullptr;
    }

    te::LevelMeasurer::Client client;
    juce::WeakReference<te::LevelMeasurer> measurer;
};

Transport::Transport (const Project& project)
    : edit (project.edit()), control (edit.getTransport()), shared (std::make_shared<SharedPlayback>()), stage (edit, OutputStage::Role::original, shared), outputLoudness (OutputLoudness::of (edit.engine)) {}

Transport::Transport (const Project& project, std::shared_ptr<SharedPlayback> ofOriginal)
    : edit (project.edit()), control (edit.getTransport()), shared (std::move (ofOriginal)), stage (edit, OutputStage::Role::alternative, shared), outputLoudness (OutputLoudness::of (edit.engine)) {}

Transport::~Transport()     { control.stop (false, true); }

te::TimePosition Transport::toTime (notation::Ticks t) const
{
    return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t)));
}

notation::Ticks Transport::toTicks (te::TimePosition t) const
{
    return notation::fromBeats (edit.tempoSequence.toBeats (t).inBeats());
}

//==============================================================================
void Transport::play()
{
    if (isPlaying()) return;
    playedFrom = position();
    if (onAboutToPlay) onAboutToPlay();
    restartLoudness();
    control.play (false);
}

void Transport::stop()          { control.stop (false, false); }
bool Transport::isPlaying() const   { return control.isPlaying(); }

void Transport::togglePlay()
{
    if (! isPlaying()) return play();
    stop();
    setPosition (playedFrom);
}

void Transport::returnToStart()
{
    const auto here = position();
    const bool wasPlaying = isPlaying();
    setPosition (! wasPlaying && here == playedFrom ? 0 : playedFrom);
    if (! wasPlaying && here == playedFrom) playedFrom = 0;
}

double Transport::seconds() const
{
    if (isPlaying())
        if (auto* context = control.getCurrentPlaybackContext())
            return juce::jmax (0.0, context->getAudibleTimelineTime().inSeconds());

    return control.getPosition().inSeconds();
}

notation::Ticks Transport::position() const     { return toTicks (te::TimePosition::fromSeconds (seconds())); }
void Transport::setPosition (notation::Ticks t) { control.setPosition (toTime (std::max<notation::Ticks> (0, t))); }

//==============================================================================
void Transport::setLooping (bool on)        { control.looping = on; }
bool Transport::isLooping() const           { return control.looping; }

void Transport::setLoopRange (Range r)
{
    control.setLoopRange ({ toTime (r.start), toTime (std::max (r.start, r.end)) });
}

Transport::Range Transport::loopRange() const
{
    const auto range = control.getLoopRange();
    return { toTicks (range.getStart()), toTicks (range.getEnd()) };
}

void Transport::setMetronome (bool on)      { edit.clickTrackEnabled = on; }
bool Transport::isMetronomeOn() const       { return edit.clickTrackEnabled; }

void Transport::audition (int trackNumber, int pitch, int velocity)
{
    for (auto* track : te::getAudioTracks (edit))
        if (Project::numberOf (track->state) == trackNumber)
            track->playGuideNote (pitch, te::MidiChannel (1), velocity, true, false, true);
}

//==============================================================================
Transport::Level Transport::take (int number, te::LevelMeasurer* source)
{
    auto& meter = meters[number];
    if (meter == nullptr) meter = std::make_unique<Meter>();
    if (source == nullptr) { meter->detach(); return {}; }
    meter->attach (*source);

    Level level { meter->client.getAndClearAudioLevel (0).dB, meter->client.getAndClearAudioLevel (1).dB };
    if (meter->client.getNumChannelsUsed() < 2) level.right = level.left;
    return level;
}

const std::vector<Transport::TrackLevel>& Transport::takeTrackLevels()
{
    levels.clear();

    for (auto* track : te::getAllTracks (edit))
        if (track->isAudioTrack() || track->isFolderTrack())
            if (auto* meter = track->pluginList.findFirstPluginOfType<te::LevelMeterPlugin>())
            {
                const int number = Project::numberOf (track->state);
                levels.push_back ({ number, take (number, &meter->measurer) });
            }

    return levels;
}

Transport::Level Transport::takeMasterLevel()
{
    auto* context = control.getCurrentPlaybackContext();
    return take (0, context != nullptr ? &context->masterLevels : nullptr);
}

Transport::Loudness Transport::loudness() const
{
    return { outputLoudness->shortTerm(), outputLoudness->integrated(), outputLoudness->range(), outputLoudness->truePeak() };
}

void Transport::restartLoudness()       { outputLoudness->restart(); }
}
