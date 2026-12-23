#pragma once

#include "dsp/control/Curve.h"
#include <algorithm>
#include <cstdint>

namespace daw::dsp
{
/** A pitch in semitones that moves to each new target over an exact number of samples. */
class Glide
{
public:
    void jump (double pitch)                { from = to = pitch; position = length = 0; }

    /** Starts from wherever the pitch is now. */
    void moveTo (double pitch, std::int64_t samples, double curveBend)
    {
        from = value();
        to = pitch;
        length = std::max<std::int64_t> (0, samples);
        position = 0;
        bend = curveBend;
    }

    void advance (std::int64_t samples)     { position = std::min (length, position + samples); }

    double value() const                    { return valueAfter (0); }
    double valueAfter (std::int64_t samples) const
    {
        const auto p = position + samples;
        return p >= length ? to : from + (to - from) * exponentialCurve ((double) p / (double) length, bend);
    }

    double target() const                   { return to; }

    /** Samples until the pitch arrives, 0 when it has. */
    std::int64_t remaining() const          { return length - position; }

private:
    double from = 60, to = 60, bend = 0;
    std::int64_t length = 0, position = 0;
};
}
