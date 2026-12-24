#pragma once

#include "dsp/synth/SynthParameters.h"

/** The wavetable synth's own controls, which follow the shared ones: three oscillators, a sub, noise, a
    sample and grains. Parameters are saved by name, but presets and automation of a running program count on
    their order, so whatever came later stands behind what was there before. */
namespace daw::dsp::wavetable
{
using namespace polysynth;

constexpr int numOscillators = 3, maxUnison = 16;
constexpr int numFirstOscillators = 2;                         // those that stand before the sub

namespace parameter
{
using namespace polysynth::parameter;
using polysynth::parameter::of;

enum Oscillator : int
{
    isOn, table, position, octave, semitones, fine,
    unison, detune, detuneCurve, blend, spread, positionSpread, warpSpread,
    warpMode, warp, modMode, modSource, modAmount,
    phase, randomPhase, level, pan, route,
    numPerOscillator
};

constexpr int oscillatorBase = numShared;

enum SubAndNoise : int
{
    subWave = oscillatorBase + numFirstOscillators * numPerOscillator, subOctave, subLevel, subRoute,
    noiseType, noiseTracking, noiseLevel, noiseRoute,
    thirdOscillator
};

enum Sample : int
{
    sampleOn = thirdOscillator + (int) numPerOscillator, sampleSound, sampleMode, sampleReverse,
    sampleStart, loopStart, loopEnd, loopFade,
    sampleRoot, sampleTracking, sampleOctave, sampleSemitones, sampleFine, sampleLevel, samplePan, sampleRoute,
    firstOfGrains
};

enum Grain : int
{
    grainOn = firstOfGrains, grainSound, grainPosition, grainScan,
    grainSize, grainDensity, grainScatter, grainPitchSpread, grainReverse, grainWidth, grainShape,
    grainRoot, grainTracking, grainOctave, grainSemitones, grainFine, grainLevel, grainPan, grainRoute,
    count
};

constexpr int of (int i, Oscillator p)
{
    return (i < numFirstOscillators ? oscillatorBase + i * numPerOscillator : (int) thirdOscillator) + p;
}
}

/** The texts that each oscillator adds, after the shared ones. */
namespace tableText
{
constexpr int file = 0, formula = 1, numPerOscillator = 2;
constexpr int sampleFile = numOscillators * numPerOscillator, grainFile = sampleFile + 1, count = grainFile + 1;
}

enum class ModMode { off, phase, frequency, amplitude, ring };

/** In the list of the first two oscillators. The third has one of its own. */
enum class ModInput { otherOscillator, sub, noise, thirdOscillator };

enum class SampleMode { once, loop, backAndForth };

namespace destination
{
using namespace polysynth::destination;
using polysynth::destination::of;

enum Oscillator : int { position, fine, detune, blend, spread, warp, modAmount, level, pan, numPerOscillator };

constexpr int oscillatorPitch = numShared;
constexpr int oscillatorBase = oscillatorPitch + numFirstOscillators;
constexpr int subLevel = oscillatorBase + numFirstOscillators * numPerOscillator, noiseLevel = subLevel + 1;

enum Later : int
{
    thirdPitch = noiseLevel + 1,
    thirdOscillator,
    samplePitch = thirdOscillator + numPerOscillator, sampleStart, sampleFine, sampleLevel, samplePan,
    grainPitch, grainPosition, grainScan, grainSize, grainDensity, grainScatter, grainPitchSpread, grainFine, grainLevel, grainPan,
    count
};

static_assert (count <= limit);

constexpr int of (int i, Oscillator d)      { return (i < numFirstOscillators ? oscillatorBase + i * numPerOscillator : (int) thirdOscillator) + d; }
constexpr int pitchOf (int i)               { return i < numFirstOscillators ? oscillatorPitch + i : (int) thirdPitch; }
}

const ParameterTable& parameterTable();
}
