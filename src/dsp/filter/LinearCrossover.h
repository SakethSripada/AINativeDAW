#pragma once

#include "dsp/delay/BlockDelay.h"
#include "dsp/spectral/MatrixConvolver.h"
#include <span>

namespace daw::dsp
{
/** Splits a stereo signal into two to six bands with the slopes of Crossover, but without turning any phase.

    One long symmetrical filter for each split takes out everything below it, and a band is the
    difference of two of them. So the bands add up to the input exactly, late by the middle of the
    filters and one partition. Before a hard hit lows can be heard to begin early, which is the price. */
class LinearCrossover
{
public:
    static constexpr int maxBands = 6, maxSplits = maxBands - 1;

    /** Allocates. Two that work side by side take turns if one is told that it is the second. */
    void prepare (double sampleRate, int maxBlockSize, int numBands, bool isSecond = false);
    /** Also takes over the frequencies at once, which means making filters, so not for the audio thread. */
    void reset();

    /** Only forgets the sound. For the audio thread. */
    void clear();

    static int latencyFor (double sampleRate);

    /** In ascending order, one fewer than there are bands. New ones are faded in one after the other. */
    void setFrequencies (std::span<const float> hz);

    /** Takes at most maxBlockSize samples. The bands stay readable until the next call. */
    void process (const float* left, const float* right, int numSamples);
    float* band (int index, std::size_t channel)            { return outputs[(std::size_t) index][channel].data(); }

private:
    static constexpr int numPartitions = 8;

    struct Split
    {
        MatrixConvolver lows;
        float wanted = 1000, loaded = 0;
    };

    void load (Split&);

    double sampleRate = 48000;
    int partition = 512, firstTurn = 0, numSplits = 0, untilNext = 0, next = 0;
    std::array<Split, maxSplits> splits;
    std::unique_ptr<Fft> fft;
    AlignedVector spectrum, kernel;
    BlockDelay whole;
    std::array<std::array<std::vector<float>, 2>, maxBands> outputs;
};
}
