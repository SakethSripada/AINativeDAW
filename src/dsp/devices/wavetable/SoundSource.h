#pragma once

#include "dsp/core/Handoff.h"
#include "dsp/grain/GrainCloud.h"
#include "dsp/grain/WrappedSound.h"
#include "dsp/synth/SynthVoice.h"

/** The two sources of a voice that play a recorded sound: one as it is, one in grains. */
namespace daw::dsp::wavetable
{
using UserSound = Handoff<SampleBuffer>;

/** What can't be ramped. A change to it crossfades. */
struct SoundConfig
{
    const SampleBuffer* buffer = nullptr;
    bool isOn = false;
    std::array<bool, polysynth::numBuses> toBus {};

    // Of the sample oscillator alone, in shares of the sound.
    SampleRegion::Loop loop = SampleRegion::Loop::off;
    bool isReversed = false;
    float loopStart = 0, loopEnd = 1, loopFade = 0;

    bool operator== (const SoundConfig&) const = default;
};

/** Where the two outputs of a source should be when the next ramp ends. */
struct SoundTarget
{
    double framesPerSample = 1;
    float gainLeft = 0, gainRight = 0;
};

/** Plays a sound from a place in it, once or around a loop. */
class SampleOscillator
{
public:
    /** The start is a share of the sound, in the order it plays. */
    void start (const SoundConfig&, UserSound::Ref, float startShare);

    /** Changes the configuration at once if it isn't still fading to the last one. */
    void configure (const SoundConfig&, const UserSound::Ref&, int fadeSamples);
    void setTarget (const SoundTarget&, int samples, bool isFirst, bool hasArrived);

    /** False while it costs nothing. */
    bool isHeard() const                        { return current.config.isOn || fadeRemaining > 0; }

    /** Adds to the buses. The counts are at the voice's own rate. */
    void render (polysynth::VoiceBuffers&, int samples);
    void stop();

private:
    struct Head
    {
        SoundConfig config;
        UserSound::Ref user;                    // keeps the sound alive while it is heard
        SampleRegion region;
        double position = 0;
        int fadeIn = 0;                         // samples until a start inside the sound is at full level
        bool hasLooped = false, isDone = true;

        void setUp (const SoundConfig&, UserSound::Ref);
        void goTo (double share);
    };

    void renderHead (Head&, polysynth::VoiceBuffers&, float share, float shareStep, int samples) const;

    Head current, previous;
    int fadeRemaining = 0, fadeLength = 1;
    double speed = 1, speedStep = 0, speedTarget = 1;
    SampleReader::Speed readSpeed;
    polysynth::Ramp left, right;
};

/** What the grain oscillator's grains are like. */
struct GrainTarget
{
    SoundTarget sound;
    float position = 0;                         // a share of the sound
    float scan = 0;                             // how fast the position moves on, 1 for the sound's own pace
    float perSecond = 20, seconds = 0.1f, scatterSeconds = 0, pitchSpread = 0, reverseShare = 0, width = 0, shape = 0;
};

/** Plays a sound as a stream of short grains around a place in it, which can stand still. */
class GrainOscillator
{
public:
    static constexpr int maxGrains = 32;

    /** Allocates. */
    void prepare();

    void start (const SoundConfig&, UserSound::Ref, std::uint64_t seed, double voiceRate);
    void configure (const SoundConfig&, const UserSound::Ref&, int fadeSamples);
    void setTarget (const GrainTarget&, int samples, bool isFirst, bool hasArrived);
    bool isHeard() const                        { return clouds[current].config.isOn || fadeRemaining > 0; }
    void render (polysynth::VoiceBuffers&, int samples);
    void stop();

private:
    struct Cloud
    {
        SoundConfig config;
        UserSound::Ref user;
        GrainCloud<WrappedSound> grains;
    };

    void renderCloud (Cloud&, polysynth::VoiceBuffers&, float share, float shareStep, int samples);

    std::array<Cloud, 2> clouds;
    std::size_t current = 0;
    int fadeRemaining = 0, fadeLength = 1;
    double rate = 96000, wandered = 0;         // frames by which the scan has moved the place
    std::uint64_t randomSeed = 1;
    GrainTarget target;
    polysynth::Ramp left, right, position;
};
}
