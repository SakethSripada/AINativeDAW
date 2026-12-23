#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

/** The contract every built-in instrument and effect implements.

    A device describes itself through its parameter table. The host adapter, the UI,
    presets and the command layer are all driven by that table, so a parameter that
    isn't in it doesn't exist and one that is needs no further wiring. */
namespace daw::dsp
{
enum class Unit  { none, percent, decibels, hertz, milliseconds, seconds, semitones, cents, beats, ratio, degrees };
enum class Scale { linear, logarithmic };

struct ParameterInfo
{
    std::string_view id;                                // stable: saved in projects, never reused
    std::string_view name;
    float min = 0, max = 1, defaultValue = 0;
    Unit unit = Unit::none;
    Scale scale = Scale::linear;                        // logarithmic needs min > 0
    std::span<const std::string_view> choices {};       // when set, the value is an index into this
    std::string_view description {};                    // one sentence: what a user hears
    bool automatable = true;                            // false for anything that changes latency
};

/** A value the device publishes for display, such as gain reduction. */
struct MeterInfo
{
    std::string_view id, name;
    Unit unit = Unit::none;
};

struct Setup
{
    double sampleRate = 48000;
    int maxBlockSize = 512;
};

struct Transport
{
    double beatsPerMinute = 120;
    double beatPosition = 0;            // at the first sample of the block
    bool isPlaying = false;
};

struct NoteEvent
{
    enum class Type : std::uint8_t { on, off, slide, pitchBend, allOff };

    Type type = Type::on;
    int sampleOffset = 0;               // within the block; events arrive sorted by this
    std::int32_t noteId = 0;            // pairs an off or slide with its on
    float pitch = 60;                   // semitones, may be fractional; the target for a slide
    float velocity = 0.8f;              // 0 to 1
    float pan = 0;                      // -1 to 1
    float slideSeconds = 0;             // time to reach the target pitch
    float bendSemitones = 0;            // pitchBend only, applies to every voice
};

/** Stereo, processed in place. Instruments receive silence and add their output. */
struct Block
{
    float* left = nullptr;
    float* right = nullptr;
    int numSamples = 0;                             // 0 to Setup::maxBlockSize
    const float* sidechainLeft = nullptr;           // null when nothing is routed
    const float* sidechainRight = nullptr;
    std::span<const NoteEvent> events {};
    Transport transport {};
};

class Processor
{
public:
    virtual ~Processor() = default;

    virtual std::string_view id() const = 0;
    virtual std::string_view name() const = 0;
    virtual bool isInstrument() const                           { return false; }
    virtual bool takesNotes() const                             { return isInstrument(); }
    virtual bool hasSidechain() const                           { return false; }
    virtual std::span<const ParameterInfo> parameters() const = 0;

    /** May allocate. Never called while process() is running. Keeps parameter values. */
    virtual void prepare (const Setup&) = 0;

    /** Clears all sound and jumps smoothed values to their targets. Must not allocate. */
    virtual void reset() = 0;

    /** Audio thread, between blocks. The device smooths, so any step must be inaudible as a click.
        The value is in real units and already within range. */
    virtual void setParameter (std::size_t index, float value) = 0;

    /** Audio thread. Must not allocate, lock, or make system calls. */
    virtual void process (Block&) = 0;

    /** Fixed between calls to prepare(). */
    virtual int latencySamples() const                          { return 0; }
    virtual double tailSeconds() const                          { return 0; }

    virtual std::span<const MeterInfo> meters() const           { return {}; }

    /** Any thread. */
    virtual float meterValue (std::size_t) const                { return 0; }
};
}
