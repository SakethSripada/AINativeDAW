#pragma once

#include "dsp/core/Math.h"
#include "dsp/core/Random.h"

namespace daw::dsp
{
/** A low-frequency oscillator read once per control step. Output is -1 to 1. */
class Lfo
{
public:
    enum class Shape { sine, triangle, saw, square, sampleAndHold };

    void start (std::uint64_t seed)
    {
        phase = 0;
        random = Random (seed);
        randomValue = random.bipolar();
        smoothed = 0;
    }

    /** The corners of saws and squares are rounded over about 1.5 ms, or they would click. */
    double advance (double hz, Shape shape, int samples, double sampleRate)
    {
        phase += hz * samples / sampleRate;

        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            randomValue = random.bipolar();
        }

        smoothed += (valueOf (shape) - smoothed) * onePoleCoefficient (0.0015, sampleRate / samples);
        return smoothed;
    }

    double value() const        { return smoothed; }

private:
    double valueOf (Shape shape) const
    {
        switch (shape)
        {
            case Shape::sine:       return std::sin (twoPi * phase);
            case Shape::triangle:   return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
            case Shape::saw:        return 1.0 - 2.0 * phase;
            case Shape::square:     return phase < 0.5 ? 1.0 : -1.0;
            case Shape::sampleAndHold: return randomValue;
        }

        return 0;
    }

    double phase = 0, smoothed = 0, randomValue = 0;
    Random random;
};
}
