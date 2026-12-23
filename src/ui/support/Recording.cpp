#include "Recording.h"

namespace daw::ui
{
Recording::Recording (commands::Session& s, const Scene& sc, Selection& sel)
    : session (s), scene (sc), selection (sel), inputs (s.project()), recorder (s, inputs)
{
    recorder.onEnded = [this] (Result<std::vector<Ref>> clips) { ended (std::move (clips)); };
    selection.addListener (this);
    session.project().edit().engine.getDeviceManager().addChangeListener (this);
    for (auto& t : scene.trackList()) tracksSeen.push_back (t.number);
}

Recording::~Recording()
{
    session.project().edit().engine.getDeviceManager().removeChangeListener (this);
    selection.removeListener (this);
}

bool Recording::check (const Status& status)
{
    if (! status && onProblem) onProblem (status.error());
    return (bool) status;
}

//==============================================================================
void Recording::toggle()
{
    if (isRecording()) return ended (recorder.stop());
    handleUpdateNowIfNeeded();

    if (inputs.armedTracks().empty())
    {
        const auto* track = scene.track (selection.track());
        if (track == nullptr || track->isGroup) { check (Error { "choose a track to record" }); return; }
        if (! arm (track->number)) return;
        armedForNow = track->number;
    }

    const auto& control = session.project().edit().getTransport();
    startedAt = notation::fromBeats (control.edit.tempoSequence.toBeats (control.getPosition()).inBeats());
    if (! check (recorder.start (countIn ? 1 : 0))) inputs.disarm (std::exchange (armedForNow, 0));
    changed();
}

void Recording::ended (Result<std::vector<Ref>> clips)
{
    inputs.disarm (std::exchange (armedForNow, 0));

    if (! clips)
    {
        if (onProblem) onProblem (clips.error());
    }
    else if (! clips->empty())
    {
        // Shows what was played in the editors.
        if (const auto* clip = scene.clip (clips->front().number); clip != nullptr && clips->size() == 1)
            selection.selectClip (clip->number, clip->owner, clip->pattern);
        else
        {
            std::vector<int> numbers;
            for (auto& c : *clips) numbers.push_back (c.number);
            selection.setClips (std::move (numbers));
        }
    }

    changed();
}

Ticks Recording::start() const
{
    const auto& control = session.project().edit().getTransport();
    if (! control.looping) return startedAt;
    return notation::fromBeats (control.edit.tempoSequence.toBeats (control.getLoopRange().getStart()).inBeats());
}

//==============================================================================
bool Recording::hasInstrument (int number) const
{
    if (const auto* track = session.project().track (number))
        for (auto* plugin : track->pluginList)
            if (plugin->isSynth()) return true;

    return false;
}

bool Recording::arm (int track)
{
    if (const auto chosen = sources.find (track); chosen != sources.end()) return check (inputs.arm (track, chosen->second));
    if (hasInstrument (track)) return check (inputs.arm (track));

    // A track without an instrument can only be meant for sound.
    if (! openAudioInputs()) return false;
    return check (inputs.arm (track, inputs.audioInputs().front().id));
}

void Recording::setArmed (int track, bool on)
{
    if (isRecording()) { check (Error { "stop recording first" }); return; }
    if (on) arm (track); else inputs.disarm (track);
    changed();
}

juce::String Recording::sourceOf (int track) const
{
    if (const auto armed = inputs.armedTracks().find (track); armed != inputs.armedTracks().end()) return armed->second;
    const auto chosen = sources.find (track);
    return chosen != sources.end() ? chosen->second : juce::String();
}

void Recording::setSource (int track, const juce::String& audioInput)
{
    sources[track] = audioInput;
    setArmed (track, true);
}

bool Recording::openAudioInputs()               { return check (inputs.openAudioInputs()); }
void Recording::setMonitoring (bool on)         { inputs.setMonitoring (on); changed(); }
void Recording::setCountIn (bool on)            { countIn = on; changed(); }

//==============================================================================
void Recording::noteOn (int pitch, int velocity)
{
    handleUpdateNowIfNeeded();
    inputs.noteOn (pitch, velocity);
}

void Recording::updateTracks()
{
    std::vector<int> now;
    for (auto& t : scene.trackList()) now.push_back (t.number);
    if (now == tracksSeen) return;

    for (int number : std::exchange (tracksSeen, now))
        if (scene.track (number) == nullptr) inputs.disarm (number);

    // A track that undo brings back is a new one to the engine.
    if (! isRecording()) inputs.connect();
}

void Recording::handleAsyncUpdate()
{
    const auto* track = scene.track (selection.track());
    inputs.setKeyboardTrack (track != nullptr && ! track->isGroup ? track->number : 0);
}

void Recording::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! isRecording()) inputs.connect();              // the sound card changed
}
}
