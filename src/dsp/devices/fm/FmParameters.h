#pragma once

#include "dsp/synth/SynthParameters.h"

/** The FM synth's own controls, which follow the shared ones: eight operators, how each modulates the
    others, and what they have in common. */
namespace daw::dsp::fm
{
using namespace polysynth;

constexpr int numOperators = 8, maxCopies = 8;

/** At 100 % an operator turns the phase of another by up to two cycles, and its own by half of one.
    The amount is squared, so that the lower half of a knob holds the sounds one looks for longest. */
constexpr float modulationDepth = 2.0f, feedbackDepth = 0.5f;

constexpr float shareOf (float percent)     { return percent * percent * 1.0e-4f; }

namespace parameter
{
using namespace polysynth::parameter;
using polysynth::parameter::of;

enum Operator : int
{
    isOn, wave, tuning, ratio, hertz, detune, offset,
    level, output, pan, route,
    velocity, keyCenter, keyBelow, keyAbove, keyTimes,
    phase, randomPhase,
    start, delay, attack, hold, decay, knee, slope, sustain, release, attackCurve, decayCurve, loop,
    from,                                           // one for each operator; the one from itself is its feedback
    numPerOperator = from + numOperators
};

constexpr int operatorBase = numShared;

enum Common : int
{
    brightness = operatorBase + numOperators * numPerOperator, times,
    unison, unisonDetune, unisonBlend, unisonSpread,
    count
};

constexpr int of (int i, Operator p)        { return operatorBase + i * numPerOperator + p; }
constexpr int modulation (int to, int by)   { return of (to, from) + by; }
}

enum class Tuning { ratio, fixed };

namespace destination
{
using namespace polysynth::destination;
using polysynth::destination::of;

enum Operator : int { ratio, detune, offset, level, output, pan, attack, decay, sustain, release, from, numPerOperator = from + numOperators };

constexpr int operatorPitch = numShared;
constexpr int operatorBase = operatorPitch + numOperators;
constexpr int brightness = operatorBase + numOperators * numPerOperator, times = brightness + 1;
constexpr int unisonDetune = times + 1, unisonBlend = unisonDetune + 1, unisonSpread = unisonBlend + 1;
constexpr int count = unisonSpread + 1;
static_assert (count <= limit);

constexpr int of (int i, Operator d)        { return operatorBase + i * numPerOperator + d; }
constexpr int modulation (int to, int by)   { return of (to, from) + by; }
}

const ParameterTable& parameterTable();
}
