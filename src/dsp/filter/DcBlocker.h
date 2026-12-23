#pragma once

#include "dsp/core/Math.h"

namespace daw::dsp
{
/** Takes away a constant offset, such as an uneven saturation curve or a filtered saturator
    leaves behind, and nothing else that can be heard: a first-order high-pass at 5 Hz.
    Sample is float, double or Double2. */
template <typename Sample = double>
class DcBlocker
{
public:
    void prepare (double sampleRate, double hz = 5.0)
    {
        const double g = std::tan (pi * hz / sampleRate);
        coefficient = g / (1.0 + g);
        reset();
    }

    void reset()                { state = {}; }

    Sample process (Sample x)
    {
        const Sample step = (x - state) * Sample (coefficient), offset = state + step;
        state = offset + step;
        return x - offset;
    }

private:
    Sample state {};
    double coefficient = 0;
};
}
