#pragma once

#include "model/Project.h"

/** Where sound and notes come in, and which tracks they go to. */
namespace daw::recording
{
/** A microphone or line input of the sound card. */
struct AudioInput
{
    juce::String id, name;
};

/** The inputs of one open project. Keyboards always play one track, the one being worked on;
    each audio input goes to the tracks that chose it.

    None of this is part of the song, so it isn't undone. Message thread only. */
class Inputs
{
public:
    explicit Inputs (const Project&);
    ~Inputs();

    /** Asks the sound card for its inputs. On macOS the first call asks for the microphone. */
    Status openAudioInputs();
    std::vector<AudioInput> audioInputs() const;

    /** What has come in since the last time this was asked, 0 to 1 and above for too loud, by the input's id. Inputs
        have to be asked for a while before they tell. */
    std::map<juce::String, float> audioLevels();
    void stopLevels();

    //==============================================================================
    /** The track that keyboards play, or 0 for none. */
    void setKeyboardTrack (int track);
    int keyboardTrack() const                           { return keyboard; }

    /** From the computer's keys or the ones on the screen; they are recorded like any other keyboard. */
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);

    //==============================================================================
    /** Ready to record this track: from an audio input, or from keyboards without one. */
    Status arm (int track, const juce::String& audioInput = {});
    void disarm (int track);
    bool isArmed (int track) const                      { return armed.contains (track); }
    const std::map<int, juce::String>& armedTracks() const { return armed; }

    /** Plays the armed audio inputs through their tracks. Off at first, as speakers would feed back. */
    void setMonitoring (bool);
    bool isMonitoring() const                           { return monitors; }

    /** Connects everything again. Needed after the sound card changes. */
    void connect();

private:
    const Project& project;
    int keyboard = 0;
    bool monitors = false;
    std::map<int, juce::String> armed;                  // track, audio input

    std::map<juce::String, std::unique_ptr<te::LevelMeasurer::Client>> meters;       // of the inputs, by their ids

    te::MidiInputDevice* keyboardDevice() const;
};
}
