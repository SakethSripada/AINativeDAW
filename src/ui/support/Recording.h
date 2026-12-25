#pragma once

#include "recording/Recorder.h"
#include "ui/support/Scene.h"
#include "ui/support/Selection.h"

namespace daw::ui
{
/** Recording and playing along in one project, as the views use it. Keyboards play the current
    track; without a track that is armed, that one is recorded too. */
class Recording final : private Selection::Listener, private juce::ChangeListener, private juce::AsyncUpdater
{
public:
    Recording (commands::Session&, Transport&, const Scene&, Selection&);
    ~Recording() override;

    std::function<void()> onChange;                     // recording, arming, or one of the choices below
    std::function<void (const Error&)> onProblem;
    std::function<void (int clip)> onRecorded;          // to show it, if it is only one

    //==============================================================================
    /** Starts recording at the playhead, or stops and keeps what was played. */
    void toggle();
    bool isRecording() const                            { return recorder.isRecording(); }

    /** Where the recording began, or the loop it goes around. */
    Ticks start() const;

    /** What has come in so far. */
    recording::Heard& heard()                           { return recorder.heard(); }

    //==============================================================================
    bool isArmed (int track) const                      { return inputs.isArmed (track); }
    void setArmed (int track, bool);

    /** The input a track is recorded from; empty means keyboards. */
    juce::String sourceOf (int track) const;
    void setSource (int track, const juce::String& audioInput);

    /** Empty until openAudioInputs, which may ask the user for the microphone. */
    std::vector<recording::AudioInput> audioInputs() const      { return inputs.audioInputs(); }
    bool openAudioInputs();
    std::map<juce::String, float> audioLevels()         { return inputs.audioLevels(); }
    void stopLevels()                                   { inputs.stopLevels(); }

    bool isMonitoring() const                           { return inputs.isMonitoring(); }
    void setMonitoring (bool);

    /** A bar of clicks before recording starts from a song that isn't playing. */
    bool hasCountIn() const                             { return countIn; }
    void setCountIn (bool);

    /** Each time around a loop becomes a take, for notes as it does for sound. */
    bool keepsPassesAsTakes() const                     { return recorder.keepsPassesAsTakes(); }
    void setKeepsPassesAsTakes (bool);

    //==============================================================================
    /** Plays the current track, as a keyboard would. */
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch)                            { inputs.noteOff (pitch); }

    /** The project changed; tracks may have come or gone. */
    void updateTracks();

private:
    commands::Session& session;
    Transport& transport;
    const Scene& scene;
    Selection& selection;
    recording::Inputs inputs;
    recording::Recorder recorder;
    std::map<int, juce::String> sources;                // chosen by the user
    std::vector<int> tracksSeen;
    int armedForNow = 0;                                // only for the recording that runs
    bool countIn = true;
    Ticks startedAt = 0;

    bool hasInstrument (int track) const;
    bool arm (int track);
    void ended (Result<std::vector<Ref>>);
    bool check (const Status&);
    void changed()                                      { if (onChange) onChange(); }

    void selectionChanged() override                    { triggerAsyncUpdate(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void handleAsyncUpdate() override;
};
}
