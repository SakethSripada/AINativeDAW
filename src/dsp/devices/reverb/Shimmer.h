#pragma once

#include "dsp/devices/reverb/ReverbSpaces.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/grain/PitchShifter.h"
#include "dsp/nonlinear/LoopSaturator.h"

namespace daw::dsp::reverb
{
enum class Interval { octaveUp, fifthUp, both, twoOctavesUp, octaveDown };

/** Takes the tail of a reverb, moves its pitch, and gives it back to go through the reverb again, so
    that each round is higher than the one before.

    Every round comes back with less power than it left with: the owner says how much power the tail
    makes of what goes into it, and the return is turned down by that. So nothing can run away. */
class Shimmer
{
public:
    static constexpr double mostReturned = 0.8;         // of the power, in each round

    /** How many times as long the tail takes to die, at most. What the tone takes away makes it shorter. */
    static double lengthening (double amount)           { return 1 / (1 - mostReturned * amount * amount); }

    /** Allocates. */
    void prepare (double sampleRate);
    void reset();

    /** The amount goes from 0, which switches it off, to 1. */
    void setAmount (float amount, double tailPower);
    void setInterval (Interval);
    void setTone (float hz)                             { tone.setHighCut (hz, true); }

    bool isOn() const                                   { return level.isMoving() || level.targetValue() > 0; }

    /** What the tail gave out over some samples becomes what goes into it one grid period later. */
    void process (const float* left, const float* right, StereoGrid& toReturn, GridSpan);

private:
    std::array<PitchShifter, 2> shifters;
    std::array<LoopSaturator, 2> saturators;
    BandLimiter tone;
    LinearSmoother level, second;                       // the return, and the other shifter's share of it
    bool wasOn = false;
};
}
