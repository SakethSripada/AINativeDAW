#pragma once

#include "dsp/synth/HeldNotes.h"
#include <array>

/** Every control of the wavetable synth, in one table. Enums give positions in it; the saved
    names are the string ids in Parameters.cpp. */
namespace daw::dsp::wavetable
{
constexpr int numOscillators = 2, numFilters = 2, numEnvelopes = 4, numLfos = 6;
constexpr int numMacros = 8, numModSlots = 64, numLfoSteps = 16, maxVoices = 64, maxUnison = 16;

namespace parameter
{
enum Global : int
{
    voices, playMode, notePriority, velocityAmount, outputLevel,
    glideMode, glideTime, glideCurve, glideScaling,
    subWave, subOctave, subLevel, subRoute,
    noiseType, noiseTracking, noiseLevel, noiseRoute,
    filterRouting,
    macros,
    numGlobals = macros + numMacros
};

enum Oscillator : int
{
    isOn, table, position, octave, semitones, fine,
    unison, detune, detuneCurve, blend, spread, positionSpread, warpSpread,
    warpMode, warp, modMode, modSource, modAmount,
    phase, randomPhase, level, pan, route,
    numPerOscillator
};

enum Filter : int { filterOn, filterType, cutoff, resonance, drive, morph, keyTracking, mix, numPerFilter };
enum Envelope : int { delay, attack, hold, decay, sustain, release, attackCurve, decayCurve, numPerEnvelope };
enum Lfo : int { shape, lfoMode, sync, rate, length, startPhase, lfoDelay, rise, smoothing, numSteps, steps, numPerLfo = steps + numLfoSteps };
enum ModSlot : int { source, destination, amount, curve, via, numPerSlot };

constexpr int oscillatorBase = numGlobals;
constexpr int filterBase = oscillatorBase + numOscillators * numPerOscillator;
constexpr int envelopeBase = filterBase + numFilters * numPerFilter;
constexpr int lfoBase = envelopeBase + numEnvelopes * numPerEnvelope;
constexpr int modBase = lfoBase + numLfos * numPerLfo;
constexpr int count = modBase + numModSlots * numPerSlot;

constexpr int of (int i, Oscillator p)      { return oscillatorBase + i * numPerOscillator + p; }
constexpr int of (int i, Filter p)          { return filterBase + i * numPerFilter + p; }
constexpr int of (int i, Envelope p)        { return envelopeBase + i * numPerEnvelope + p; }
constexpr int of (int i, Lfo p)             { return lfoBase + i * numPerLfo + p; }
constexpr int of (int i, ModSlot p)         { return modBase + i * numPerSlot + p; }
}

enum class PlayMode { poly, mono, legato };
enum class GlideMode { off, legato, always };
enum class Route { both, filter1, filter2, direct };
enum class Routing { serial, parallel };
enum class ModMode { off, phase, frequency, amplitude, ring };
enum class ModInput { otherOscillator, sub, noise };

/** Where modulation comes from. Projects save these numbers: add new ones at the end. */
namespace source
{
constexpr int none = 0, envelope = 1, lfo = envelope + numEnvelopes, macro = lfo + numLfos;
constexpr int velocity = macro + numMacros, note = velocity + 1, random = note + 1;
constexpr int pressure = random + 1, timbre = pressure + 1, wheel = timbre + 1, count = wheel + 1;
}

/** What modulation can move. Projects save these numbers: add new ones at the end. */
namespace destination
{
enum Oscillator : int { position, fine, detune, blend, spread, warp, modAmount, level, pan, numPerOscillator };
enum Filter : int { cutoff, resonance, drive, morph, mix, numPerFilter };
enum Envelope : int { attack, decay, sustain, release, numPerEnvelope };

constexpr int none = 0, pitch = 1, oscillatorPitch = 2;
constexpr int oscillatorBase = oscillatorPitch + numOscillators;
constexpr int subLevel = oscillatorBase + numOscillators * numPerOscillator, noiseLevel = subLevel + 1, volume = noiseLevel + 1;
constexpr int filterBase = volume + 1;
constexpr int envelopeBase = filterBase + numFilters * numPerFilter;
constexpr int lfoRate = envelopeBase + numEnvelopes * numPerEnvelope;
constexpr int count = lfoRate + numLfos;

constexpr int of (int i, Oscillator d)      { return oscillatorBase + i * numPerOscillator + d; }
constexpr int of (int i, Filter d)          { return filterBase + i * numPerFilter + d; }
constexpr int of (int i, Envelope d)        { return envelopeBase + i * numPerEnvelope + d; }

/** Full modulation of a pitch destination, in semitones either way. */
constexpr float pitchRange = 48;
}

/** Decibel levels at or below this are silent. */
constexpr float silentDb = -60;

struct ParameterTable
{
    std::array<ParameterInfo, (std::size_t) parameter::count> info;

    /** True for lists and whole numbers, which change at once instead of gliding. */
    std::array<bool, (std::size_t) parameter::count> isStepped;

    /** The parameter behind each modulation destination, or -1 for none and the pitches. */
    std::array<int, (std::size_t) destination::count> destinationParameter;
};

const ParameterTable& parameterTable();

/** Between a real value and its place in the range, 0 to 1. */
float toNormal (const ParameterInfo&, float value);
float fromNormal (const ParameterInfo&, float normal);
}
