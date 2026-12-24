#pragma once

#include "dsp/synth/SynthParameters.h"

/** The wavetable synth's own controls, which follow the shared ones: two oscillators, a sub and noise. */
namespace daw::dsp::wavetable
{
using namespace polysynth;

constexpr int numOscillators = 2, maxUnison = 16;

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
    subWave = oscillatorBase + numOscillators * numPerOscillator, subOctave, subLevel, subRoute,
    noiseType, noiseTracking, noiseLevel, noiseRoute,
    count
};

constexpr int of (int i, Oscillator p)      { return oscillatorBase + i * numPerOscillator + p; }
}

/** The texts that each oscillator adds, after the shared ones. */
namespace tableText
{
constexpr int file = 0, formula = 1, numPerOscillator = 2;
}

enum class ModMode { off, phase, frequency, amplitude, ring };
enum class ModInput { otherOscillator, sub, noise };

namespace destination
{
using namespace polysynth::destination;
using polysynth::destination::of;

enum Oscillator : int { position, fine, detune, blend, spread, warp, modAmount, level, pan, numPerOscillator };

constexpr int oscillatorPitch = numShared;
constexpr int oscillatorBase = oscillatorPitch + numOscillators;
constexpr int subLevel = oscillatorBase + numOscillators * numPerOscillator, noiseLevel = subLevel + 1;
constexpr int count = noiseLevel + 1;

constexpr int of (int i, Oscillator d)      { return oscillatorBase + i * numPerOscillator + d; }
}

const ParameterTable& parameterTable();
}
