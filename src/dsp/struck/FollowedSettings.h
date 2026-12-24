#pragma once

#include "dsp/core/Math.h"
#include <array>

namespace daw::dsp::struck
{
/** The settings of a device, which come at any time, and where they are heard: each follows gently, a
    step for every tick. */
template <std::size_t count>
class FollowedSettings
{
public:
    void set (std::size_t index, float value)       { goals[index] = value; }

    /** As it was set, for lists and whole numbers. */
    float goal (std::size_t index) const            { return goals[index]; }
    int whole (std::size_t index) const             { return (int) std::lround (goals[index]); }

    float operator[] (std::size_t index) const      { return second[index]; }
    float share (std::size_t index) const           { return second[index] * 0.01f; }

    void snap()                                     { first = second = goals; }

    /** Two steps in a row, so that the movement starts as gently as it ends. */
    void follow (std::size_t index, float part)
    {
        first[index] += (goals[index] - first[index]) * part;
        second[index] += (first[index] - second[index]) * part;
    }

    void follow (float part)                        { for (std::size_t i = 0; i < count; ++i) follow (i, part); }

private:
    std::array<float, count> goals {}, first {}, second {};
};

/** A value that is the same line from tick to tick. */
struct Slope
{
    double value = 0, step = 0;

    void aim (double goal, double samples, bool isFirst)
    {
        if (isFirst) value = goal;
        step = (goal - value) / samples;
    }

    void advance (int samples)                      { value += step * samples; }
};
}
