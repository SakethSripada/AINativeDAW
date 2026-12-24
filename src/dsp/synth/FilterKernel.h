#pragma once

#include <cstdint>

namespace daw::dsp::polysynth
{
enum class FilterFamily { onePair, twoPairs, ladder, formant, comb, diode };

/** What a filter ramps through. The meaning of the later values depends on the family. */
struct FilterValues
{
    enum Shared { dry, wet, drive, firstSpecific };

    enum StateVariable { g = firstSpecific, damping, high, band, low, limit, damping2, band2 };
    enum LadderValue { stageGain = firstSpecific, feedback, tap0, tap1, tap2, tap3, tap4 };
    enum Formant { g1 = firstSpecific, g2, g3, formantDamping, gain1, gain2, gain3 };
    enum Diode { diodeGain = firstSpecific, diodeFeedback, diode1, diode2, diode3, diode4 };
    enum Comb { delay = firstSpecific, combFeedback, combDamping };

    static constexpr int count = 11;
    float v[count];
};

/** One voice's place in the kernel: its ramp and the memory of up to three pairs of
    integrators, or four ladder stages, for left and right. */
struct FilterLane
{
    FilterValues value {}, step {};
    bool isMoving = false;
    float memory[6][2] {};
};

/** Four stereo voices processed together. Unused places point at spare memory. */
struct FilterBatch
{
    static constexpr int size = 4;

    FilterLane* lanes[size];
    float* left[size];
    float* right[size];
    bool isMoving = false, isDriven = false;
};

/** Filters in place and moves every ramp on. Audio buffers need room for the sample count
    rounded up to a multiple of four. */
using FilterKernel = void (*) (FilterFamily, const FilterBatch&, int numSamples);

FilterKernel baselineFilterKernel();
FilterKernel fastestFilterKernel();
}
