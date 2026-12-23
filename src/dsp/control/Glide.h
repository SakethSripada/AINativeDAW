#pragma once

#include "dsp/core/Math.h"

namespace daw::dsp
{
/** Moves a pitch to a target over an exact number of samples, along a curve. */
class Glide
{
public:
    void jumpTo (double pitch)
    {
        from = to = pitch;
        elapsed = length = 0;
    }

    /** Starts from wherever the pitch is now. A curve from -1 to 1 moves early for positive
        values and late for negative ones. */
    void glideTo (double pitch, double seconds, double sampleRate, float curveAmount)
    {
        from = value();
        to = pitch;
        elapsed = 0;
        length = std::max (0, (int) std::lround (seconds * sampleRate));
        curve = curveAmount * 8.0;
    }

    void advance (int samples)      { elapsed = std::min (length, elapsed + samples); }
    int samplesLeft() const         { return length - elapsed; }
    double target() const           { return to; }

    double value() const
    {
        if (elapsed >= length)
            return to;

        const double x = (double) elapsed / length;
        const double shaped = std::abs (curve) < 0.01 ? x : std::expm1 (-curve * x) / std::expm1 (-curve);
        return from + (to - from) * shaped;
    }

private:
    double from = 60, to = 60, curve = 0;
    int elapsed = 0, length = 0;
};
}
