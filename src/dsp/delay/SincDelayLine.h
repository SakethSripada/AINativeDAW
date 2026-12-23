#pragma once

#include "dsp/delay/SincTable.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>

namespace daw::dsp
{
/** A single-channel delay for reads that recirculate or are modulated, where four-point
    interpolation would dull the sound a little on every pass. The start of the ring is
    repeated after its end, so any short stretch can be read as one contiguous run. */
class SincDelayLine
{
public:
    static constexpr int maxRun = 32;

    /** The shortest interpolated delay: a kernel needs samples on both sides. */
    static constexpr double minInterpolatedDelay = 8.0;

    void prepare (int maxDelay)
    {
        table = &SincTable::taps16();
        const auto size = std::bit_ceil ((std::size_t) maxDelay + 2 * maxRun);
        data.assign (size + maxRun, 0.0f);
        mask = size - 1;
        writeIndex = 0;
    }

    void reset()                            { std::fill (data.begin(), data.end(), 0.0f); }
    std::size_t storageSize() const         { return data.size(); }

    /** Clears part of the storage, for spreading a reset over many blocks. */
    void clearRange (std::size_t start, std::size_t count)
    {
        if (start < data.size())
            std::fill_n (data.begin() + (std::ptrdiff_t) start, std::min (count, data.size() - start), 0.0f);
    }

    void push (float x)
    {
        writeIndex = (writeIndex + 1) & mask;
        store (writeIndex, x);
    }

    /** Pushes up to maxRun samples. */
    void push (const float* x, int count)
    {
        for (int i = 0; i < count; ++i)
            push (x[i]);
    }

    /** A delay of zero returns the sample just pushed. */
    float read (int delay) const            { return data[(writeIndex - (std::size_t) delay) & mask]; }

    /** Up to maxRun consecutive samples, the first of them `delay` samples old. */
    const float* run (int delay) const      { return data.data() + ((writeIndex - (std::size_t) delay) & mask); }

    /** The delay must be at least minInterpolatedDelay. */
    float read (double delay, int cutoff = 0) const
    {
        const int older = (int) std::ceil (delay);
        const double fraction = older - delay;

        if (fraction == 0.0 && cutoff == 0)
            return read (older);

        const int half = table->taps() / 2;
        return table->read (run (older + half - 1) + half - 1, fraction, cutoff);
    }

    int cutoffFor (double speed) const      { return table->cutoffFor (speed); }

private:
    void store (std::size_t index, float x)
    {
        data[index] = x;

        if (index < (std::size_t) maxRun)
            data[mask + 1 + index] = x;
    }

    const SincTable* table = nullptr;
    std::vector<float> data;
    std::size_t mask = 0, writeIndex = 0;
};
}
