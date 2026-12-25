#pragma once

#include "dsp/filter/Svf.h"
#include <cstdint>
#include <vector>

namespace daw::dsp
{
/** The low end of a sound, kept for comparing how its waves lie against those of another. For measuring finished audio, as
    it allocates. */
class LowSignal
{
public:
    static constexpr double highest = 150.0;            // Hz

    void prepare (double sampleRate);
    void process (const float* left, const float* right, int numSamples);

    const std::vector<float>& samples() const           { return kept; }
    double rate() const                                 { return keptRate; }

private:
    Svf first, second;
    Svf::Coefficients firstShape, secondShape;
    std::vector<float> kept;
    double keptRate = 4000;
    int every = 12, untilNext = 0;
};

/** How two sounds add up below LowSignal::highest, over the time that both play. Levels are in decibels against what
    they have on average if their waves are unrelated: 3 at most for two that are alike, and far below 0 if they cancel. */
struct LowAlignment
{
    double seconds = 0;                                 // that both play
    float now = 0;
    float best = 0, delay = 0;                          // with the second this many milliseconds later, or earlier below 0
    float flipped = 0;                                  // with the second upside down, where it is

    static constexpr float farthest = 12.0f;            // milliseconds, half a wave at 42 Hz
};

/** For sounds measured over the same time, each at its gain. */
LowAlignment alignmentOf (const LowSignal& first, const LowSignal& second, float gainOfFirst = 1, float gainOfSecond = 1);
}
