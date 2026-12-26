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

Transport::Transport (const Project& p)
    : project (p), edit (p.edit()), control (edit.getTransport()), shared (std::make_shared<SharedPlayback>()), stage (edit, OutputStage::Role::original, shared), outputLoudness (OutputLoudness::of (edit.engine)) { metronome::applyVolume (edit); songloop::write (project, songloop::read (project)); refreshLoop(); }

Transport::Transport (const Project& p, std::shared_ptr<SharedPlayback> ofOriginal)
    : project (p), edit (p.edit()), control (edit.getTransport()), shared (std::move (ofOriginal)), stage (edit, OutputStage::Role::alternative, shared), outputLoudness (OutputLoudness::of (edit.engine)) { metronome::applyVolume (edit); songloop::write (project, songloop::read (project)); refreshLoop(); }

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

    if (auto s = songloop::read (project); s.mode == LoopMode::clip)
    {
        s.at = playedFrom;
        songloop::write (project, s);
    }

    refreshLoop();
    stopsAtSongEnd = playedFrom < songEnd;
    if (onAboutToPlay) onAboutToPlay();
    restartLoudness();
    control.play (false);
    startTimerHz (updatesPerSecond);
}

bool Transport::record (int countInBars)
{
    const bool wasPlaying = isPlaying();
    if (! wasPlaying) playedFrom = position();
    if (loopMode() == LoopMode::song || ! isLooping()) borrowLoop (std::nullopt);
    else refreshLoop();

    // Recorded is what is heard now, and not what the loop would go around after this round.
    if (isLoopWaiting) { const auto now = control.getLoopRange(); borrowLoop (Range { toTicks (now.getStart()), toTicks (now.getEnd()) }); }

    // There is nothing to record behind the end of the loop.
    if (const auto loop = loopRange(); isLooping() && ! wasPlaying && playedFrom >= loop.end) setPosition (playedFrom = loop.start);

    using CountIn = te::Edit::CountIn;
    edit.setCountInMode (wasPlaying || countInBars <= 0 ? CountIn::none : countInBars == 1 ? CountIn::oneBar : CountIn::twoBar);
    control.record (false);
    startTimerHz (updatesPerSecond);
    return control.isRecording();
}

void Transport::stop()
{
    const bool wasPlaying = isPlaying();

    // While the clicks before a recording count, the playhead is still on its way there.
    const auto* context = control.getCurrentPlaybackContext();
    const bool isCounting = control.isRecording() && edit.getNumCountInBeats() > 0
                              && context != nullptr && context->getUnloopedPosition() < control.getTimeWhenStarted();

    const auto here = isCounting ? toTime (playedFrom) : playhead();
    control.stop (false, false);
    if (wasPlaying) control.setPosition (here);         // the engine's own is a little behind
    update();
}

bool Transport::isPlaying() const   { return control.isPlaying(); }

void Transport::togglePlay()
{
    if (isPlaying()) stopAndReturn(); else play();
}

void Transport::stopAndReturn()
{
    stop();
    if (! staysWhereStopped) setPosition (playedFrom);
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

void Transport::setPosition (notation::Ticks t)
{
    t = std::max<notation::Ticks> (0, t);
    if (control.isRecording()) stop();                  // or the engine would stay where the recording ended
    control.setPosition (toTime (t));
    stopsAtSongEnd = t < songEnd;
    if (onJump) onJump (t);
}

void Transport::setMetronome (bool on)      { edit.clickTrackEnabled = on; }
bool Transport::isMetronomeOn() const       { return edit.clickTrackEnabled; }
metronome::Volume Transport::metronomeVolume() const                { return metronome::volume (edit.engine); }
void Transport::setMetronomeVolume (metronome::Volume v)            { metronome::setVolume (edit, v); }

te::AudioTrack* Transport::audioTrack (int number) const    { return dynamic_cast<te::AudioTrack*> (project.track (number)); }

void Transport::audition (int number, int pitch, int velocity, Audition how)
{
    endAudition();
    auto* track = audioTrack (number);
    if (track == nullptr) return;
    track->playGuideNote (pitch, te::MidiChannel (1), velocity, true, true, how == Audition::brief);
    if (how == Audition::held) auditioned = number;
}

void Transport::endAudition()
{
    if (auto* track = audioTrack (std::exchange (auditioned, 0))) track->turnOffGuideNotes();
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
