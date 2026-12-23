#pragma once

#include "dsp/core/Double2.h"
#include "dsp/core/Math.h"
#include <array>

namespace daw::dsp
{
/** Runs part of a device at twice the sample rate, with a few samples of delay.

    The filters are elliptic halfbands split into two chains of all-passes. Going up and
    back down passes the audio band through both chains in turn, so the round trip is itself
    an all-pass: flat in level, with a small phase shift near 20 kHz. Signals meant to be
    mixed must therefore all make the trip. */
class HalfbandDesign
{
public:
    static constexpr int maxStages = 8;

    HalfbandDesign() = default;

    /** Passes 20 kHz and rejects images by at least 95 dB. What runs at the doubled rate may
        have a delay of its own, given here in samples at the lower rate. */
    explicit HalfbandDesign (double sampleRate, double enclosedDelay = 0)
    {
        const double transition = std::min (0.25, (sampleRate - 40000.0) / (2.0 * sampleRate));
        numStages = transition > 0.2 ? 4 : transition > 0.06 ? 6 : 8;
        designStages (transition);

        double delay = enclosedDelay;

        for (int i = 0; i < numStages; ++i)
            delay += delayOf (stages[(std::size_t) i]);

        // One more all-pass makes the delay at low frequencies a whole number of samples.
        // Adding more than one sample there makes it add less at the top, where the
        // halfbands delay more, so that transients also land on the reported sample.
        latency = (int) std::ceil (delay + 1.0);
        const double missing = latency - delay;
        alignment = (1.0 - missing) / (1.0 + missing);
    }

    std::array<double, maxStages> stages {};            // even ones belong to the first chain
    int numStages = 0;
    double alignment = 1;
    int latency = 0;                                    // of the round trip, at the lower rate

private:
    static double delayOf (double coefficient)          { return (1.0 - coefficient) / (1.0 + coefficient); }

    /** The closed form for elliptic halfband filters, with theta functions as short series. */
    void designStages (double transition)
    {
        const double tangent = std::tan ((1.0 - 2.0 * transition) * pi / 4.0), k = tangent * tangent;
        const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root);
        const double q = e + 2.0 * std::pow (e, 5) + 15.0 * std::pow (e, 9) + 150.0 * std::pow (e, 13);
        const double order = 2 * numStages + 1;

        for (int stage = 0; stage < numStages; ++stage)
        {
            const double angle = (stage + 1) * pi / order;
            double above = 0, below = 0.5;

            for (int i = 0; i < 8; ++i)
            {
                const double sign = i % 2 == 0 ? 1.0 : -1.0;
                above += sign * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * angle);
                below += i > 0 ? sign * std::pow (q, i * i) * std::cos (2 * i * angle) : 0.0;
            }

            const double w = std::sqrt (q) * above * above / (below * below);
            const double x = std::sqrt ((1.0 - w * k) * (1.0 - w / k)) / (1.0 + w);
            stages[(std::size_t) stage] = (1.0 - x) / (1.0 + x);
        }
    }
};

/** The two all-pass chains. One instance serves one direction of one stereo signal. */
class HalfbandChains
{
public:
    void reset()                                        { x1.fill ({}); y1.fill ({}); }

    /** Filters one value through each chain. */
    void process (Double2& even, Double2& odd, const HalfbandDesign& design)
    {
        for (int i = 0; i < design.numStages; i += 2)
        {
            even = step ((std::size_t) i, even, design.stages[(std::size_t) i]);
            odd = step ((std::size_t) i + 1, odd, design.stages[(std::size_t) i + 1]);
        }
    }

private:
    std::array<Double2, HalfbandDesign::maxStages> x1, y1;

    Double2 step (std::size_t i, Double2 x, double coefficient)
    {
        const Double2 y = x1[i] + (x - y1[i]) * coefficient;
        x1[i] = x;
        y1[i] = y;
        return y;
    }
};

class HalfbandUpsampler
{
public:
    void reset()                                        { chains.reset(); }

    std::array<Double2, 2> process (Double2 x, const HalfbandDesign& design)
    {
        std::array<Double2, 2> y { x, x };
        chains.process (y[0], y[1], design);
        return y;
    }

private:
    HalfbandChains chains;
};

/** Includes the stage that aligns the round trip to a whole sample. */
class HalfbandDownsampler
{
public:
    void reset()                                        { chains.reset(); lastInput = lastOutput = {}; }

    Double2 process (Double2 first, Double2 second, const HalfbandDesign& design)
    {
        chains.process (second, first, design);
        const Double2 x = (first + second) * 0.5;
        lastOutput = lastInput + (x - lastOutput) * design.alignment;
        lastInput = x;
        return lastOutput;
    }

private:
    HalfbandChains chains;
    Double2 lastInput, lastOutput;
};
}
