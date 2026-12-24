#pragma once

#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Random.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/synth/LaneFilter.h"
#include "dsp/synth/SynthPatch.h"
#include "dsp/synth/VoicePool.h"
#include <memory>

namespace daw::dsp::polysynth
{
/** Which filter a slot holds. While a change crossfades, both the old and the new one run. */
struct FilterChoice
{
    bool isOn = false;
    FilterType type = FilterType::lowPass24;

    bool operator== (const FilterChoice&) const = default;
};

struct FilterSlot
{
    std::array<FilterChoice, 2> choices;
    std::size_t current = 0;
    int fadeRemaining = 0;                      // samples until only the current one is heard
};

/** What every voice needs to know at a control tick. */
struct VoiceContext
{
    const Patch* patch = nullptr;
    double sampleRate = 48000;                  // of the output
    int oversampling = 2;
    double harmonicLimitHz = 76000;
    float bendSemitones = 0;
    float channelPressure = 0, wheel = 0;       // 0 to 1

    std::array<FilterSlot, numFilters> filters;
    std::array<LfoSettings, numLfos> lfos;
    std::array<double, numLfos> freeCycles {};  // of the free-running LFOs, at this moment
    std::array<EnvelopeSettings, numEnvelopes> envelopes;

    FilterKernel filterKernel = nullptr;

    double voiceRate() const                    { return sampleRate * oversampling; }
};

/** Audio inside the synth runs in pieces of at most one control tick, at the voices' own rate.
    The extra room is for kernels that write whole vectors. */
constexpr int samplesPerTick = 32, maxPiece = samplesPerTick * 2, pieceRoom = maxPiece + 8;

struct alignas (32) StereoPiece
{
    float left[pieceRoom], right[pieceRoom];

    void clear()                                { *this = {}; }
};

/** What leads to filter 1, to filter 2 and straight to the output. */
constexpr std::size_t numBuses = 3;

struct VoiceBuffers
{
    std::array<StereoPiece, numBuses> buses;
};

/** The part of a voice that makes its raw sound, which is what tells one synth from another. It
    lives as long as the voice. Everything here happens on the audio thread. */
class VoiceSound
{
public:
    virtual ~VoiceSound() = default;

    /** Where everything should be when the next ramp ends. */
    struct Target
    {
        const Destinations& destinations;
        double pitch = 60;                      // with glide, bends and modulation
        int samples = 0;                        // length of the ramp, at the output's rate
        bool isFirst = false;                   // since start(): there is nothing to move from
        bool hasArrived = false;                // the previous ramp was played to its end
        Random& random;
        float velocity = 1;
    };

    virtual void start (const VoiceContext&, Random&) = 0;

    /** A note of the mono mode has taken over, so what has a beginning begins again: envelopes of the sound's own, or
        a sample. Just before the setTarget() of the same moment. */
    virtual void retrigger()                                {}
    virtual void release()                                  {}

    /** Whether there is nothing to hear for now, so that the voice can rest. */
    virtual bool isSilent() const                           { return false; }

    /** Whether nothing will be heard unless the note starts again. A voice that was let go ends with this. */
    virtual bool hasEnded() const                           { return false; }

    /** How loud its own envelopes leave it, 0 to 1. */
    virtual float level() const                             { return 1; }

    virtual void setTarget (const VoiceContext&, const Target&) = 0;

    /** Adds to the buses, at the voices' rate. The samples are counted at the output's. */
    virtual void render (const VoiceContext&, VoiceBuffers&, int samples) = 0;

    /** Follows each piece, whether it was rendered or passed over in silence. */
    virtual void finishPiece (int samples) = 0;

    /** Lets go of whatever it shares. Sound stops at once. */
    virtual void stop() = 0;
};

/** A value that moves in a straight line to its target. */
struct Ramp
{
    float value = 0, step = 0, target = 0;

    void jump (float x)                     { value = target = x; step = 0; }
    void aim (float x, int samples, bool hasArrived)
    {
        if (hasArrived)
            value = target;
        target = x;
        step = (target - value) / (float) samples;
    }
    void advance (int samples)              { value += step * (float) samples; }
};

/** Remembers the last conversion, since most levels stand still most of the time. */
struct LevelGain
{
    float db = silentDb, gain = 0;

    float operator() (float newDb);
};

/** One sounding note. */
class Voice
{
public:
    struct Note
    {
        std::int32_t id = 0;
        float pitch = 60, velocity = 0.8f, pan = 0, bend = 0;
        bool isOdd = false;                     // every other note is
    };

    /** The filters' delay memory: one span for each combination of slot, choice and channel. */
    using CombMemory = std::array<std::span<float>, numFilters * 2 * 2>;
    void setMemory (const CombMemory& memory)   { combMemory = memory; }

    /** How long filters can be heard after the sound itself has ended. Some would whistle forever. */
    static constexpr double longestRing = 2.0;

    /** Before anything else. */
    void setSound (std::unique_ptr<VoiceSound> s)   { sound = std::move (s); }
    bool hasSound() const                       { return sound != nullptr; }

    void start (const Note&, double startPitch, std::uint64_t randomSeed);
    void release (float releaseVelocity);
    void fadeOut (int samples)                  { fade.start (samples); }

    /** Silences the voice at once. */
    void kill();

    /** Moves to a new pitch over a number of samples without restarting anything. */
    void moveTo (double pitch, std::int64_t samples, double curve);

    /** What a finger does to this note alone. Followed smoothly. */
    struct Expression
    {
        float bend = 0;                         // semitones
        float pressure = 0, timbre = 0;         // 0 to 1
    };

    Expression expression;

    /** Where the pitch is heading. */
    double targetPitch() const                  { return targetPitchInSemitones; }

    /** Takes over another key in the single-voice modes. */
    void setNoteId (std::int32_t id)            { noteNumber = id; }
    void retrigger()                            { mustRetrigger = needsTick = true; }

    bool isActive() const                       { return state != State::idle; }
    bool isReleased() const                     { return state == State::released; }
    bool isFading() const                       { return fade.isActive(); }
    bool isHeld() const                         { return state == State::held && ! isFading(); }
    std::int32_t noteId() const                 { return noteNumber; }

    /** How much would be missed if the voice stopped. A note on its way up counts in full. */
    float level() const;

    bool isTickDue() const                      { return needsTick || remaining == 0; }

    /** Works out where everything should be at the end of the next ramp, which ends at the
        shared control tick or, if that comes first, exactly where a slide arrives. */
    void tick (const VoiceContext&, int samplesToSharedTick);

    /** Samples until this voice needs its next tick. */
    int samplesToTick() const                   { return remaining; }

    /** False while the amplitude envelope rests at zero, when the voice costs nothing. */
    bool isAudible() const                      { return ! isResting; }

    void render (const VoiceContext& c, VoiceBuffers& buffers, int samples)     { sound->render (c, buffers, samples); }
    LaneFilter& filter (std::size_t slot, std::size_t choice)      { return filters[slot][choice]; }
    void startFilter (std::size_t slot, std::size_t choice, FilterType);

    /** Takes away the DC that phase modulation and driven filters leave, applies the amplitude envelope and adds the voice to the output, at the voice rate. */
    void mix (const VoiceContext&, StereoPiece& input, StereoPiece& output, int samples);

    /** Lets time pass. Call it once for every piece, after rendering if there was any. */
    void finishPiece (int samples);

private:
    enum class State { idle, held, released };

    void begin (const VoiceContext&);
    void catchUp (const VoiceContext&);
    void followExpression (const VoiceContext&);
    void evaluate (const VoiceContext&);
    void updateFilters (const VoiceContext&, bool hasArrived);
    LfoSettings lfoSettings (const VoiceContext&, std::size_t index) const;

    State state = State::idle;
    std::int32_t noteNumber = 0;
    float velocity = 0, releaseVelocity = 0, pan = 0;
    bool isOdd = false;
    Expression heard;                           // on its way to the expression
    std::uint64_t seed = 0;
    Random random;

    // Events set these, and the tick that follows on the same sample acts on them.
    bool isNew = false, mustRetrigger = false, mustRelease = false, mustMove = false, needsTick = false;
    double targetPitchInSemitones = 60, moveCurve = 0;
    std::int64_t moveSamples = 0;

    bool isResting = false;
    float leftOver = 0;                         // the loudest since the last tick, with what the filters still give out
    int quietFor = 0;                           // samples; echoes of a comb filter come this far apart
    FadeOut ringOut;                            // of what the filters give out once the sound has ended
    int planned = 0, remaining = 0;             // samples in the current ramp, and left of it
    FadeOut fade;

    Glide glide;
    std::array<Envelope, numEnvelopes> envelopes, nextEnvelopes;

    // The shared settings, or this voice's own while modulation reaches them.
    std::array<const EnvelopeSettings*, numEnvelopes> envelopeSettings {};
    std::array<EnvelopeSettings, numEnvelopes> ownEnvelopeSettings;

    std::array<Lfo, numLfos> lfos, nextLfos;
    std::array<bool, numLfos> isLfoAsleep {};
    std::array<int, numLfos> lfoSleep {};       // samples an unused LFO has yet to catch up with

    std::array<float, (std::size_t) source::count> sourceValues {};
    Destinations destinations {};
    Ramp gainLeft, gainRight;
    LevelGain volumeGain;

    std::unique_ptr<VoiceSound> sound;

    std::array<std::array<LaneFilter, 2>, numFilters> filters;
    CombMemory combMemory;
    VoiceDcBlocker dcBlocker;
};
}
