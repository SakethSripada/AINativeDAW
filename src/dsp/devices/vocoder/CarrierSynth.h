#pragma once

#include "dsp/control/Glide.h"
#include "dsp/devices/vocoder/VocoderParameters.h"
#include "dsp/synth/FactoryTables.h"
#include "dsp/synth/UnisonOscillator.h"
#include "dsp/synth/VoicePool.h"

namespace daw::dsp
{
/** The synth inside the vocoder: up to eight notes of a steady, bright wave. Until the first note
    arrives, it can play a few of its own. */
class CarrierSynth
{
public:
    /** Settings move on once in so many samples. */
    static constexpr int tick = 16;

    struct Settings
    {
        vocoder::Wave wave = vocoder::saw;
        double octave = 0, detuneCents = 0, glideSeconds = 0;
        float noise = 0;                                // 0 to 1
        std::array<float, 3> idlePitches {};
        int numIdle = 0;
    };

    /** Allocates, and builds the tables if nobody has yet. */
    void prepare (double sampleRate);
    void reset();

    /** At the start of a tick. */
    void handle (const NoteEvent&, const Settings&);

    /** Replaces both outputs. Call with whole ticks, or parts of one that add up to it. `within` is how far
        into its tick the first sample is. */
    void render (const Settings&, float* left, float* right, int within, int numSamples);

private:
    struct Voice
    {
        UnisonOscillator oscillator;
        Glide pitch;
        std::int32_t noteId = 0;
        float bend = 0, velocity = 1, gain = 0;
        bool isOn = false, isHeld = false, isStolen = false;
        bool isFresh = true;                            // hasn't sounded yet
        bool isIdle = false;                            // nobody played it

        bool isActive() const                           { return isOn; }
        bool isFading() const                           { return isStolen; }
        bool isReleased() const                         { return ! isHeld; }
        float level() const                             { return gain; }
        void kill()                                     { isOn = false; }
        void fadeOut (int)                              { isStolen = true; isHeld = false; }
    };

    static constexpr int maxNotes = 8;

    Voice& start (double pitch, float velocity, const Settings&);
    void updateIdle (const Settings&);
    void beginTick (Voice&, const Settings&);

    double sampleRate = 48000;
    OscillatorKernel kernel {};
    std::array<UnisonOscillator::Config, 3> configs;    // for each wave
    std::array<float, 3> positions {};                  // in the tables
    VoicePool<Voice, maxNotes> voices;
    Random phases { 3 }, hiss { 7 };                    // two, as the phase of a note must not depend on when the noise was drawn
    double lastPitch = -1;
    float wheel = 0;
    bool hasPlayed = false;
    std::array<float, 3> idle {};
    int numIdle = 0;
};
}
