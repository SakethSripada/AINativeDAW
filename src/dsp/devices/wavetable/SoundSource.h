#pragma once

#include "dsp/core/Handoff.h"
#include "dsp/grain/BoundedSound.h"
#include "dsp/grain/GrainCloud.h"
#include "dsp/synth/SynthVoice.h"

/** The two sources of a voice that play a recorded sound: one as it is, one in grains. */
namespace daw::dsp::wavetable
{
using UserSound = Handoff<SampleBuffer>;

/** What can't be ramped. A change to it crossfades. */
struct SoundConfig
{
    const SampleBuffer* buffer = nullptr;
    int root = 60;                              // the key that plays it as it is
    bool isOn = false;
    std::array<bool, polysynth::numBuses> toBus {};

    // Of the sample oscillator alone, in shares of the sound. Left as they are where they mean nothing.
    SampleRegion::Loop loop = SampleRegion::Loop::off;
    bool isReversed = false;
    float loopStart = 0, loopEnd = 1, loopFade = 0;

    bool operator== (const SoundConfig&) const = default;

    bool canPlay() const                        { return isOn && buffer != nullptr && buffer->numFrames() > 0; }

    /** How fast to read it for the key 0 without any tuning. */
    double baseSpeed (double tracking, double voiceRate) const
    {
        return buffer != nullptr ? buffer->sampleRate() / voiceRate * std::exp2 (-tracking * root / 12.0) : 1.0;
    }
};

/** Where pitch and level of a source should be when the next ramp ends. */
struct SoundTarget
{
    double semitones = 0;                       // all of it, but without what the root takes away
    double tracking = 1;                        // how much of the key's pitch is in there
    double voiceRate = 96000;
    float gainLeft = 0, gainRight = 0;
};

/** Plays a sound from a place in it, once or around a loop. */
class SampleOscillator
{
public:
    /** Also for a source that is off, which may be turned on while the note sounds. The start is a share
        of the sound, in the order it plays. */
    void start (const SoundConfig&, UserSound::Ref, float startShare);

    /** Begins again from a start, crossfading. */
    void restart (float startShare)             { startAt = startShare; mustRestart = true; }

    /** Changes the configuration unless it is still fading to the last one. Call it before every ramp. */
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
        double position = 0, baseSpeed = 1;
        SampleReader::Speed readSpeed;
        int fadeIn = 0;                         // samples until a start inside the sound is at full level
        bool hasLooped = false, isDone = true;

        void setUp (const SoundConfig&, UserSound::Ref);
        void goTo (double share);
        void goOnFrom (const Head&);
    };

    void renderHead (Head&, polysynth::VoiceBuffers&, float share, float shareStep, int samples) const;

    Head current, previous;
    float startAt = 0;
    bool mustRestart = false;
    int fadeRemaining = 0, fadeLength = 1;
    double speed = 1, speedStep = 0, speedTarget = 1;           // over the base speed of each head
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

    /** Also for a source that is off. */
    void start (const SoundConfig&, UserSound::Ref, std::uint64_t seed, double voiceRate);

    /** Takes the scan back to the position. */
    void restart()                              { wandered = 0; }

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
        GrainCloud<BoundedSound> grains;
        double baseSpeed = 1;
    };

    void renderCloud (Cloud&, polysynth::VoiceBuffers&, float share, float shareStep, int samples);

    std::array<Cloud, 2> clouds;
    std::size_t current = 0;
    int fadeRemaining = 0, fadeLength = 1;
    bool isSameCloud = false;                   // the two that fade play the same grains
    double rate = 96000, speed = 1;
    double wandered = 0;                        // frames by which the scan has moved the place
    double position = 0, positionStep = 0;      // exact, since a long sound has more frames than a float can count
    std::uint64_t randomSeed = 1;
    GrainTarget target;
    polysynth::Ramp left, right;
};
}
