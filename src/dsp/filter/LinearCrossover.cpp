#include "dsp/filter/LinearCrossover.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** Partitions of 512 samples up to 50 kHz, and as many milliseconds at higher rates. */
int partitionFor (double sampleRate)
{
    int size = 512;
    while (sampleRate > 50000.0 * size / 512) size *= 2;
    return size;
}
}

int LinearCrossover::latencyFor (double sampleRate)     { return partitionFor (sampleRate) * (1 + numPartitions / 2); }

void LinearCrossover::prepare (double rate, int maxBlockSize, int numBands, bool isSecond)
{
    sampleRate = rate;
    partition = partitionFor (rate);
    numSplits = numBands - 1;
    firstTurn = isSecond ? partition / (2 * std::max (1, numSplits)) : 0;
    const int length = partition * numPartitions;
    fft = std::make_unique<Fft> (length);
    spectrum.assign ((std::size_t) length, 0.0f);
    kernel.assign ((std::size_t) length, 0.0f);
    whole.prepare (latencyFor (rate), maxBlockSize);

    for (int i = 0; i < numSplits; ++i) splits[(std::size_t) i].lows.prepare (partition, numPartitions);
    for (auto& b : outputs) for (auto& channel : b) channel.assign ((std::size_t) maxBlockSize, 0.0f);
    reset();
}

void LinearCrossover::reset()
{
    clear();

    for (int i = 0; i < numSplits; ++i)
    {
        auto& s = splits[(std::size_t) i];
        load (s);
        s.lows.switchToLoaded (false);
    }
}

void LinearCrossover::clear()
{
    whole.reset();
    untilNext = next = 0;

    for (int i = 0; i < numSplits; ++i)
    {
        // A filter that was still to be faded in has to be loaded again.
        auto& s = splits[(std::size_t) i];
        if (s.lows.isFading()) s.loaded = 0;
        s.lows.reset (firstTurn + i * partition / numSplits);
    }
}

void LinearCrossover::setFrequencies (std::span<const float> hz)
{
    for (std::size_t i = 0; i < std::min (hz.size(), splits.size()); ++i) splits[i].wanted = hz[i];
}

/** The low side of two Butterworth filters in a row, 1 / (1 + (f / split)^4), as a symmetrical filter. */
void LinearCrossover::load (Split& s)
{
    s.loaded = s.wanted;
    const int length = partition * numPartitions, middle = length / 2;
    const double perBin = sampleRate / length / (double) s.wanted;

    const auto gainAt = [&] (int bin) { const double x = perBin * bin, x2 = x * x; return 1.0 / (1.0 + x2 * x2); };
    spectrum[0] = 1.0f;
    spectrum[1] = (float) gainAt (middle);
    for (int bin = 1; bin < middle; ++bin)
    {
        spectrum[(std::size_t) (2 * bin)] = (float) gainAt (bin);
        spectrum[(std::size_t) (2 * bin + 1)] = 0.0f;
    }

    fft->inverse (spectrum.data(), kernel.data());
    std::rotate (kernel.begin(), kernel.begin() + middle, kernel.end());

    // The ends are faded, and what that takes away from the lowest lows is given back.
    double sum = 0;
    for (int i = 0; i < length; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos (twoPi * i / length), flat = std::min (1.0, 2.0 * window);
        kernel[(std::size_t) i] *= (float) flat;
        sum += (double) kernel[(std::size_t) i];
    }
    for (auto& x : kernel) x /= (float) sum;

    for (int p = 0; p < numPartitions; ++p)
    {
        s.lows.loadPartition (0, p, kernel.data() + p * partition);
        s.lows.copyPartition (0, 1, p);
    }
}

void LinearCrossover::process (const float* left, const float* right, int numSamples)
{
    // One new filter for each partition, since making one takes as long as some of them.
    if (untilNext <= 0)
    {
        for (int tried = 0; tried < numSplits; ++tried)
        {
            auto& s = splits[(std::size_t) next];
            next = (next + 1) % std::max (1, numSplits);
            if (s.wanted == s.loaded) continue;
            load (s);
            s.lows.fadeToLoaded (false);
            break;
        }
        untilNext += partition;
    }
    untilNext -= numSamples;

    whole.push (left, right, numSamples);
    const float* input[] { left, right };

    for (int i = 0; i < numSplits; ++i)
    {
        auto& out = outputs[(std::size_t) i];
        for (std::size_t c = 0; c < 2; ++c) std::copy_n (input[c], numSamples, out[c].data());
        splits[(std::size_t) i].lows.process (out[0].data(), out[1].data(), numSamples);
    }

    for (std::size_t c = 0; c < 2; ++c)
    {
        std::copy_n (whole.delayed (c), numSamples, outputs[(std::size_t) numSplits][c].data());
        for (int i = numSplits; i > 0; --i)
            for (int n = 0; n < numSamples; ++n) outputs[(std::size_t) i][c][(std::size_t) n] -= outputs[(std::size_t) i - 1][c][(std::size_t) n];
    }
}
}
