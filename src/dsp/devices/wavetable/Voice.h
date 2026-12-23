#pragma once

#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Handoff.h"
#include "dsp/devices/wavetable/LaneFilter.h"
#include "dsp/devices/wavetable/Patch.h"
#include "dsp/synth/UnisonOscillator.h"
#include "dsp/synth/VoicePool.h"

namespace daw::dsp::wavetable
{
enum SoundSource : std::size_t { oscillator1, oscillator2, subOscillator, noise, numSoundSources };

/** The parts of a sound source that can't be ramped, and where it goes. */
struct SourceConfig
{
    UnisonOscillator::Config oscillator;
    bool isOn = false;
    std::array<bool, 3> toBus {};               // filter 1, filter 2, straight to the output
    ModMode modMode = ModMode::off;
    SoundSource modulator = oscillator2;

    bool operator== (const SourceConfig&) const = default;
};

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

using UserTable = Handoff<Wavetable>;

/** What every voice needs to know at a control tick. */
struct VoiceContext
{
    const Patch* patch = nullptr;
    double sampleRate = 48000;                  // of the output
    int oversampling = 2;
    double harmonicLimitHz = 76000;
    float bendSemitones = 0;
    float channelPressure = 0, wheel = 0;       // 0 to 1

    std::array<SourceConfig, numSoundSources> sources;
    std::array<UserTable::Ref, numOscillators> userTables;      // those the sources point to
    std::array<FilterSlot, numFilters> filters;
    std::array<LfoSettings, numLfos> lfos;
    std::array<double, numLfos> freeCycles {};  // of the free-running LFOs, at this moment
    std::array<EnvelopeSettings, numEnvelopes> envelopes;

    OscillatorKernel oscillatorKernel = nullptr;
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

struct VoiceBuffers
{
    std::array<StereoPiece, 3> buses;           // as in SourceConfig
};

/** One sounding note. */
class Voice
{
public:
    struct Note
    {
        std::int32_t id = 0;
        float pitch = 60, velocity = 0.8f, pan = 0, bend = 0;
    };

    /** The filters' delay memory: one span for each combination of slot, choice and channel. */
    using CombMemory = std::array<std::span<float>, numFilters * 2 * 2>;
    void setMemory (const CombMemory& memory)   { combMemory = memory; }

    void start (const Note&, double startPitch, std::uint64_t randomSeed);
    void release();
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

    void renderSources (const VoiceContext&, VoiceBuffers&, int samples);
    LaneFilter& filter (std::size_t slot, std::size_t choice)      { return filters[slot][choice]; }
    void startFilter (std::size_t slot, std::size_t choice, FilterType);

    /** Applies the amplitude envelope and adds the voice to the output, at the voice rate. */
    void mix (const VoiceContext&, const StereoPiece& input, StereoPiece& output, int samples);

    /** Lets time pass. Call it once for every piece, after rendering if there was any. */
    void finishPiece (int samples);

private:
    enum class State { idle, held, released };

    struct Part
    {
        UnisonOscillator oscillator;
        SourceConfig config;
        UserTable::Ref userTable;               // keeps the table alive while it is heard
        double swing = 0;                       // phase gathered by frequency modulation, in cycles
    };

    /** A sound source, and the one it replaces while a change to its configuration crossfades. */
    struct Source
    {
        Part current, previous;
        int fadeRemaining = 0;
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

    using SourceValues = std::array<float, (std::size_t) source::count>;

    void begin (const VoiceContext&);
    void catchUp (const VoiceContext&);
    void followExpression (const VoiceContext&);
    void evaluate (const VoiceContext&);
    void updateSources (const VoiceContext&, bool isFirst, bool hasArrived);
    void updateFilters (const VoiceContext&, bool hasArrived);
    LfoSettings lfoSettings (const VoiceContext&, std::size_t index) const;
    void startSources (const VoiceContext&);

    /** Remembers the last conversion, since most levels stand still most of the time. */
    struct LevelGain
    {
        float db = silentDb, gain = 0;

        float operator() (float newDb);
    };

    using Modulators = std::array<StereoPiece, numSoundSources>;
    void renderModulators (const VoiceContext&, Modulators&, int voiceSamples) const;
    void renderPart (const VoiceContext&, std::size_t source, Part&, const Modulators&, VoiceBuffers&, int voiceSamples);
    void findModulators();
    bool isNeeded (std::size_t source, const Part& part) const      { return part.config.isOn || isModulating[source]; }
    UnisonOscillator::Target sourceTarget (const VoiceContext&, std::size_t source);

    State state = State::idle;
    std::int32_t noteNumber = 0;
    float velocity = 0, pan = 0;
    Expression heard;                           // on its way to the expression
    std::uint64_t seed = 0;
    Random random;

    // Events set these, and the tick that follows on the same sample acts on them.
    bool isNew = false, mustRetrigger = false, mustRelease = false, mustMove = false, needsTick = false;
    double targetPitchInSemitones = 60, moveCurve = 0;
    std::int64_t moveSamples = 0;

    bool isResting = false;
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
    std::array<LevelGain, numSoundSources> sourceGains;

    std::array<Source, numSoundSources> sources;
    std::array<bool, numSoundSources> isModulating {};          // others, so its phase is needed even if it is off
    std::array<Ramp, numOscillators> modulationDepth;

    std::array<std::array<LaneFilter, 2>, numFilters> filters;
    CombMemory combMemory;
};
}
