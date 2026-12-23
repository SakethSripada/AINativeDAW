#pragma once

#include "dsp/core/Math.h"

namespace daw::dsp
{
/** The saturation inside a feedback loop. Quiet sound passes through untouched at unity
    gain; above a knee it bends towards a ceiling, which is what lets feedback go over 100%.
    Drive lowers the knee and the ceiling.

    Antiderivative antialiasing is applied to the difference between output and input rather
    than to the output, so it can't dull the part of the signal that isn't being bent. That
    leaves loud sound near Nyquist partly unbent, so the ceiling is also enforced directly. */
class LoopSaturator
{
public:
    void reset()        { previous = 0; }

    /** drive is 0 to 1. */
    float process (float input, float drive)
    {
        const double x = input, last = previous;
        previous = x;

        const double knee = 1.0 - drive, range = 0.6 - 0.25 * drive;

        if (std::abs (x) <= knee && std::abs (last) <= knee)
            return input;

        const double difference = x - last;
        const double bent = std::abs (difference) < 1.0e-5
                              ? bend (0.5 * (x + last), knee, range)
                              : (integral (x, knee, range) - integral (last, knee, range)) / difference;
        return (float) std::clamp (x + bent, -knee - range, knee + range);
    }

private:
    /** What the curve adds to a straight line. */
    static double bend (double x, double knee, double range)
    {
        const double over = std::abs (x) - knee;
        return over <= 0.0 ? 0.0 : std::copysign (range * std::tanh (over / range) - over, x);
    }

    static double integral (double x, double knee, double range)
    {
        const double over = std::abs (x) - knee;

        if (over <= 0.0)
            return 0.0;

        // log (cosh (u)) without overflow
        const double u = over / range;
        const double logCosh = u + std::log1p (std::exp (-2.0 * u)) - std::numbers::ln2;
        return range * range * logCosh - 0.5 * over * over;
    }

    double previous = 0;
};
}
