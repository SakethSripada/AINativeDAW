#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace daw::dsp::sampler
{
enum Parameter : std::size_t
{
    mode, voiceMode, voices,
    root, transpose, tune,
    start, end, reverse, normalise,
    loopMode, loopStart, loopEnd, loopCrossfade,
    attack, hold, decay, sustain, release, velocity,
    glideMode, glideTime, glideCurve,
    pitchAmount, pitchAttack, pitchDecay,
    filterType, cutoff, resonance, keyTracking,
    filterAmount, filterAttack, filterDecay, filterSustain, filterRelease,
    lfo1Rate, lfo1Shape, lfo1Target, lfo1Amount,
    lfo2Rate, lfo2Shape, lfo2Target, lfo2Amount,
    chokeGroup, chokeFade,
    pan, level,
    numParameters
};

enum class PlayMode { oneShot, gate, toggle };
enum class VoiceMode { poly, mono, legato };
enum class LoopMode { off, forward, pingPong, untilRelease };
enum class GlideMode { off, legato, always };
enum class LfoTarget { pitch, cutoff, volume, pan };

inline constexpr std::string_view playModes[] { "One-shot", "Gate", "Toggle" };
inline constexpr std::string_view voiceModes[] { "Poly", "Mono", "Legato" };
inline constexpr std::string_view loopModes[] { "Off", "Forward", "Ping-pong", "Until release" };
inline constexpr std::string_view glideModes[] { "Off", "Legato", "Always" };
inline constexpr std::string_view filterTypes[] { "Off", "Low-pass 12", "Low-pass 24", "High-pass 12", "High-pass 24", "Band-pass", "Notch" };
inline constexpr std::string_view lfoShapes[] { "Sine", "Triangle", "Saw", "Square", "Random" };
inline constexpr std::string_view lfoTargets[] { "Pitch", "Cutoff", "Volume", "Pan" };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[mode]          = { "mode", "Mode", 0, 2, 0, none, linear, playModes, "One-shot plays to the end, gate stops with the note, toggle stops on the next press." };
    t[voiceMode]     = { "voiceMode", "Voices", 0, 2, 0, none, linear, voiceModes, "Mono cuts the last note; legato bends it to the new pitch while notes overlap." };
    t[voices]        = { "voices", "Polyphony", 1, 64, 16, none, linear, {}, "How many notes can sound at once." };
    t[root]          = { "root", "Root", 0, 127, 60, semitones, linear, {}, "The note that plays the sample at its original pitch." };
    t[transpose]     = { "transpose", "Transpose", -48, 48, 0, semitones, linear, {}, "Shifts the pitch." };
    t[tune]          = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[start]         = { "start", "Start", 0, 100, 0, percent, linear, {}, "Where new notes start in the sample." };
    t[end]           = { "end", "End", 0, 100, 100, percent, linear, {}, "Where the sample stops." };
    t[reverse]       = { "reverse", "Reverse", 0, 1, 0, none, linear, common::offOn, "Plays new notes backwards." };
    t[normalise]     = ParameterInfo { "normalise", "Normalise", 0, 1, 0, none, linear, common::offOn, "Raises quiet samples to full level." }.storedAs ("normalise");
    t[loopMode]      = { "loopMode", "Loop", 0, 3, 0, none, linear, loopModes, "Repeats part of the sample until the note ends." };
    t[loopStart]     = { "loopStart", "Loop start", 0, 100, 0, percent, linear, {}, "Where the loop starts in the sample." };
    t[loopEnd]       = { "loopEnd", "Loop end", 0, 100, 100, percent, linear, {}, "Where the loop jumps back." };
    t[loopCrossfade] = { "loopCrossfade", "Loop crossfade", 0, 500, 10, milliseconds, linear, {}, "Blends the end of the loop into its start, up to half its length." };
    t[attack]        = { "attack", "Attack", 0.01f, 10000, 0.2f, milliseconds, logarithmic, {}, "How long the sound takes to fade in." };
    t[hold]          = { "hold", "Hold", 0.01f, 10000, 0.01f, milliseconds, logarithmic, {}, "How long it stays at full level before the decay." };
    t[decay]         = { "decay", "Decay", 1, 30000, 500, milliseconds, logarithmic, {}, "How long it takes to fall to the sustain level." };
    t[sustain]       = { "sustain", "Sustain", 0, 100, 100, percent, linear, {}, "The level held after the decay." };
    t[release]       = { "release", "Release", 1, 10000, 15, milliseconds, logarithmic, {}, "How long the sound rings after the note ends." };
    t[velocity]      = { "velocity", "Velocity", 0, 100, 60, percent, linear, {}, "How much softer notes play quieter." };
    t[glideMode]     = { "glideMode", "Glide", 0, 2, 1, none, linear, glideModes, "Which notes slide in from the previous pitch. Legato needs mono or legato voices." };
    t[glideTime]     = { "glideTime", "Glide time", 1, 5000, 80, milliseconds, logarithmic, {}, "How long a glide takes." };
    t[glideCurve]    = { "glideCurve", "Glide curve", -100, 100, 0, percent, linear, {}, "Moves the pitch late below zero and early above it." };
    t[pitchAmount]   = { "pitchAmount", "Pitch envelope", -48, 48, 0, semitones, linear, {}, "How far the pitch envelope bends each note." };
    t[pitchAttack]   = { "pitchAttack", "Pitch attack", 0.01f, 10000, 0.01f, milliseconds, logarithmic, {}, "How long the pitch envelope takes to rise." };
    t[pitchDecay]    = { "pitchDecay", "Pitch decay", 1, 10000, 100, milliseconds, logarithmic, {}, "How long the pitch takes to settle." };
    t[filterType]    = { "filterType", "Filter", 0, 6, 0, none, linear, filterTypes, "The filter each note passes through." };
    t[cutoff]        = { "cutoff", "Cutoff", 20, 20000, 20000, hertz, logarithmic, {}, "The frequency the filter works at." };
    t[resonance]     = { "resonance", "Resonance", 0, 100, 0, percent, linear, {}, "Emphasis at the cutoff." };
    t[keyTracking]   = { "keyTracking", "Key tracking", 0, 200, 0, percent, linear, {}, "How much the cutoff follows the pitch." };
    t[filterAmount]  = { "filterAmount", "Filter envelope", -96, 96, 0, semitones, linear, {}, "How far the filter envelope moves the cutoff." };
    t[filterAttack]  = { "filterAttack", "Filter attack", 0.01f, 10000, 0.01f, milliseconds, logarithmic, {}, "How long the filter envelope takes to rise." };
    t[filterDecay]   = { "filterDecay", "Filter decay", 1, 30000, 300, milliseconds, logarithmic, {}, "How long the filter envelope takes to fall." };
    t[filterSustain] = { "filterSustain", "Filter sustain", 0, 100, 0, percent, linear, {}, "Where the filter envelope stays while the note is held." };
    t[filterRelease] = { "filterRelease", "Filter release", 1, 10000, 100, milliseconds, logarithmic, {}, "How long the filter envelope takes to end." };
    t[lfo1Rate]      = { "lfo1.rate", "LFO 1 rate", 0.01f, 100, 5, hertz, logarithmic, {}, "The speed of LFO 1." };
    t[lfo1Shape]     = { "lfo1.shape", "LFO 1 shape", 0, 4, 0, none, linear, lfoShapes, "The movement of LFO 1." };
    t[lfo1Target]    = { "lfo1.target", "LFO 1 target", 0, 3, 0, none, linear, lfoTargets, "What LFO 1 moves." };
    t[lfo1Amount]    = { "lfo1.amount", "LFO 1 amount", 0, 100, 0, percent, linear, {}, "How far LFO 1 moves it, up to an octave of pitch or four of cutoff." };
    t[lfo2Rate]      = { "lfo2.rate", "LFO 2 rate", 0.01f, 100, 5, hertz, logarithmic, {}, "The speed of LFO 2." };
    t[lfo2Shape]     = { "lfo2.shape", "LFO 2 shape", 0, 4, 0, none, linear, lfoShapes, "The movement of LFO 2." };
    t[lfo2Target]    = { "lfo2.target", "LFO 2 target", 0, 3, 1, none, linear, lfoTargets, "What LFO 2 moves." };
    t[lfo2Amount]    = { "lfo2.amount", "LFO 2 amount", 0, 100, 0, percent, linear, {}, "How far LFO 2 moves it, up to an octave of pitch or four of cutoff." };
    t[chokeGroup]    = { "chokeGroup", "Choke group", 0, 32, 0, none, linear, {}, "Notes in the same group cut each other off. Zero is no group." };
    t[chokeFade]     = { "chokeFade", "Choke fade", 0.5f, 50, 3, milliseconds, logarithmic, {}, "How quickly a cut note fades." };
    t[pan]           = { "pan", "Pan", -100, 100, 0, percent, linear, {}, "Left or right." };
    t[level]         = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
