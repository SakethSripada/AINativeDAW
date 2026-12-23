#pragma once

#include <vector>

namespace daw::dsp
{
/** Sinc kernels with a fixed number of taps, for reading a signal that is still arriving. A
    kernel that widens with speed, as SincTable's do, would need samples that aren't there
    yet. These give up some treble instead when reading faster than real time.

    Whole-sample positions at normal speed return the sample itself. Available with 8, 16
    and 32 taps. */
template <int numTaps>
class FixedSincTable
{
public:
    /** The first call builds the table, so make it from prepare(). */
    static const FixedSincTable& shared();

    /** The kernel set that keeps aliasing down when reading at this speed. */
    int cutoffFor (double speed) const;

    /** Fills `kernel` with the weights for a position `fraction` (0 to 1) past the centre
        sample. Apply them to the samples from centre - numTaps / 2 + 1 upwards. */
    void kernelAt (double fraction, int cutoff, float* kernel) const
    {
        const auto& rows = banks[(std::size_t) cutoff];
        const double scaled = fraction * numPhases;
        const int phase = (int) scaled;
        const float t = (float) (scaled - phase);
        const float* a = rows.data() + (std::size_t) phase * numTaps;
        const float* b = a + (phase < numPhases ? numTaps : 0);

        for (int i = 0; i < numTaps; ++i)
            kernel[i] = a[i] + t * (b[i] - a[i]);
    }

    /** Four running sums, so that compilers can use vector instructions without being
        allowed to reorder floating point sums. */
    static float dot (const float* x, const float* kernel)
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
        alignas (32) float kernel[numTaps];
        kernelAt (fraction, cutoff, kernel);
        return dot (centre - numTaps / 2 + 1, kernel);
    }

private:
    FixedSincTable (int numCutoffs, double kaiserBeta);

    static constexpr int numPhases = 512;
    std::vector<std::vector<float>> banks;
};
}
