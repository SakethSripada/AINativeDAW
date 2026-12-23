#pragma once

#include <vector>

namespace daw::dsp
{
/** Kaiser-windowed sinc kernels for reading between samples, with lower cutoffs for reading
    faster than real time. Whole-sample positions at normal speed return the sample itself. */
class SincTable
{
public:
    static constexpr int maxTaps = 32;

    /** Shared tables. The first call builds the table, so make it from prepare(). */
    static const SincTable& taps32();
    static const SincTable& taps16();
    static const SincTable& taps8();

    int taps() const    { return numTaps; }

    /** The kernel set that keeps aliasing down when reading at this speed. */
    int cutoffFor (double speed) const;

    /** Fills `kernel` with taps() weights for a position `fraction` (0 to 1) past the centre
        sample. Apply them to the samples from centre - taps() / 2 + 1 upwards. */
    void kernelAt (double fraction, int cutoff, float* kernel) const
    {
        const double scaled = fraction * numPhases;
        const int phase = (int) scaled;
        const float t = (float) (scaled - phase);
        const float* a = weights.data() + ((std::size_t) cutoff * (numPhases + 1) + (std::size_t) phase) * (std::size_t) numTaps;
        const float* b = a + (phase < numPhases ? numTaps : 0);

        for (int i = 0; i < numTaps; ++i)
            kernel[i] = a[i] + t * (b[i] - a[i]);
    }

    /** Four running sums, so that compilers can use vector instructions without being
        allowed to reorder floating point sums. */
    static float dot (const float* x, const float* kernel, int numTaps)
    {
        float sum[4] {};

        for (int i = 0; i < numTaps; i += 4)
            for (int j = 0; j < 4; ++j)
                sum[j] += x[i + j] * kernel[i + j];

        return (sum[0] + sum[1]) + (sum[2] + sum[3]);
    }

    /** `centre` points at the sample just before the position to read. */
    float read (const float* centre, double fraction, int cutoff = 0) const
    {
        alignas (32) float kernel[maxTaps];
        kernelAt (fraction, cutoff, kernel);
        return dot (centre - numTaps / 2 + 1, kernel, numTaps);
    }

private:
    SincTable (int numTaps, int numCutoffs, double kaiserBeta);

    static constexpr int numPhases = 512;
    int numTaps, numCutoffs;
    std::vector<float> weights;
};
}
