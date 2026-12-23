#pragma once

#include "dsp/core/Math.h"

namespace daw::dsp
{
/** Moves to each new target in a straight line over a fixed time. Use it for gains. */
class LinearSmoother
{
public:
    void prepare (double sampleRate, double seconds)
    {
        rampLength = std::max (1, (int) std::lround (sampleRate * seconds));
        snap (target);
    }

    void snap (float value)     { current = target = value; remaining = 0; }

    void setTarget (float value)
    {
        if (value == target)
            return;

        target = value;
        remaining = rampLength;
        step = (target - current) / (float) rampLength;
    }

    float next()
    {
        if (remaining == 0)
            return target;

        current = --remaining == 0 ? target : current + step;
        return current;
    }

    bool isMoving() const       { return remaining > 0; }
    float targetValue() const   { return target; }

private:
    float current = 0, target = 0, step = 0;
    int remaining = 0, rampLength = 1;
};

/** Approaches the target exponentially in log2, so equal times cover equal musical
    intervals. Use it for frequencies. Values must be positive. */
class FrequencySmoother
{
public:
    void prepare (double sampleRate, double seconds)
    {
        coefficient = (float) onePoleCoefficient (seconds, sampleRate);
        current = target;
    }

    void snap (float hz)        { current = target = std::log2 (hz); }
    void snapToTarget()         { current = target; }
    void setTarget (float hz)   { target = std::log2 (hz); }

    float next()
    {
        current += (target - current) * coefficient;

        if (std::abs (target - current) < 1.0e-5f)
            current = target;

        return std::exp2 (current);
    }

    bool isMoving() const       { return current != target; }

private:
    float current = 10, target = 10, coefficient = 1;
};
}
