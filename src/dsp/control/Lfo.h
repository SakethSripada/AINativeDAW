#pragma once

#include "dsp/core/Math.h"
#include <array>
#include <cstdint>
#include <string_view>

namespace daw::dsp
{
/** Note lengths that a tempo-synced rate can take. */
struct SyncedLength
{
    static constexpr std::array<std::string_view, 24> names {
        "1/64", "1/32 triplet", "1/32", "1/16 triplet", "1/32 dotted", "1/16", "1/8 triplet", "1/16 dotted", "1/8",
        "1/4 triplet", "1/8 dotted", "1/4", "1/2 triplet", "1/4 dotted", "1/2", "1/2 dotted",
        "1 bar", "1.5 bars", "2 bars", "3 bars", "4 bars", "8 bars", "16 bars", "32 bars" };

    static constexpr std::array<double, names.size()> beats {
        1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2,
        2.0 / 3, 3.0 / 4, 1, 4.0 / 3, 3.0 / 2, 2, 3,
        4, 6, 8, 12, 16, 32, 64, 128 };

    static constexpr int quarter = 11;
};

enum class LfoShape { sine, triangle, sawUp, sawDown, square, sampleAndHold, smoothRandom, steps, points };

/** What restarts the cycle. */
enum class LfoMode
{
    trigger,        // each note
    free,           // nothing: every note hears the same movement
    oneShot,        // each note, stopping at the end of one cycle
    envelope        // as oneShot, but from 0 to 1 instead of -1 to 1
};

struct LfoSettings
{
    static constexpr int maxSteps = 16;

    LfoShape shape = LfoShape::sine;
    LfoMode mode = LfoMode::trigger;
    double cyclesPerSample = 0;
    double startPhase = 0;                      // 0 to 1
    double delay = 0, rise = 0;                 // samples
    double smoothing = 0;                       // time constant in samples
    int numSteps = 8;
    std::array<float, maxSteps> steps {};       // -1 to 1, for the drawn shapes
};

/** A low-frequency oscillator, evaluated at control rate. The state is small and copyable:
    copy it and advance the copy to look ahead. */
class Lfo
{
public:
    void start (std::uint64_t randomSeed);
    void advance (int samples, const LfoSettings&);

    /** As advance(), without working out the value. Call settle() before using it again. */
    void skip (int samples, const LfoSettings&);

    /** Locks the cycle to a shared position. Call it before advance() in free mode. */
    void setCycles (double totalCycles)         { cycles = totalCycles; }

    /** -1 to 1, or 0 to 1 in envelope mode. */
    float value (const LfoSettings&) const;

    /** Jumps the smoothing to the current value. */
    void settle (const LfoSettings&);

    /** The shape alone, for display and for modulation at audio rate. The seed chooses the
        random shapes' values. */
    static float shapeAt (const LfoSettings&, double cycles, std::uint64_t seed);

private:
    float raw (const LfoSettings&) const;

    double cycles = 0, age = 0;
    float smoothed = 0;
    std::uint64_t seed = 0;
};
}
