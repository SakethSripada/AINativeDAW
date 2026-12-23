#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::bass808
{
enum Parameter : std::size_t
{
    mode, transpose, tune,
    attack, hold, decay, release, velocity,
    punch, punchTime, drop, dropTime,
    shape, harmonics, click, clickTone, clickTime,
    drive, driveCurve, tone,
    phase, retrigger, glideMode, glideTime, glideCurve,
    keepLevel, level,
    numParameters
};

enum class PlayMode { gate, oneShot };
enum class Retrigger { restart, carryOn };
enum class GlideMode { off, legato, always };

inline constexpr std::string_view playModes[] { "Gate", "One-shot" };
inline constexpr std::string_view driveCurves[] { "Soft", "Tube", "Hard" };
inline constexpr std::string_view retriggerModes[] { "Restart", "Continue" };
inline constexpr std::string_view glideModes[] { "Off", "Legato", "Always" };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[mode]       = { "mode", "Mode", 0, 1, 0, none, linear, playModes, "Gate stops with the note, one-shot rings for the whole decay." };
    t[transpose]  = { "transpose", "Transpose", -24, 24, 0, semitones, linear, {}, "Shifts the pitch." };
    t[tune]       = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[attack]     = { "attack", "Attack", 0.01f, 20, 0.5f, milliseconds, logarithmic, {}, "How long the sound takes to fade in." };
    t[hold]       = { "hold", "Hold", 0, 1000, 0, milliseconds, linear, {}, "How long it stays at full level before the decay." };
    t[decay]      = { "decay", "Decay", 50, 20000, 1800, milliseconds, logarithmic, {}, "How long the note takes to die away." };
    t[release]    = { "release", "Release", 5, 2000, 60, milliseconds, logarithmic, {}, "How long the sound rings after the note ends." };
    t[velocity]   = { "velocity", "Velocity", 0, 100, 50, percent, linear, {}, "How much softer notes play quieter." };
    t[punch]      = { "punch", "Punch", 0, 48, 18, semitones, linear, {}, "How far above the note the pitch starts." };
    t[punchTime]  = { "punchTime", "Punch time", 2, 80, 18, milliseconds, logarithmic, {}, "How quickly the punch falls to the note." };
    t[drop]       = { "drop", "Drop", 0, 12, 0, semitones, linear, {}, "A second, slower fall in pitch." };
    t[dropTime]   = { "dropTime", "Drop time", 50, 800, 250, milliseconds, logarithmic, {}, "How quickly the drop falls to the note." };
    t[shape]      = { "shape", "Shape", 0, 100, 10, percent, linear, {}, "Blends the body from sine to triangle." };
    t[harmonics]  = { "harmonics", "Harmonics", 0, 100, 20, percent, linear, {}, "Adds overtones that small speakers can play, chosen to suit each note." };
    t[click]      = { "click", "Click", 0, 100, 20, percent, linear, {}, "A short burst of noise at the start of the note." };
    t[clickTone]  = { "clickTone", "Click tone", 300, 12000, 3000, hertz, logarithmic, {}, "How bright the click is." };
    t[clickTime]  = { "clickTime", "Click time", 1, 15, 4, milliseconds, logarithmic, {}, "How long the click lasts." };
    t[drive]      = { "drive", "Drive", 0, 36, 6, decibels, linear, {}, "Distorts the sound at much the same peak level. Zero is clean." };
    t[driveCurve] = { "driveCurve", "Drive curve", 0, 2, 0, none, linear, driveCurves, "Soft is round, tube adds even harmonics, hard clips." };
    t[tone]       = { "tone", "Tone", 60, 20000, 4000, hertz, logarithmic, {}, "Removes everything above this frequency." };
    t[phase]      = { "phase", "Phase", 0, 360, 0, degrees, linear, {}, "Where in the wave each note starts." };
    t[retrigger]  = { "retrigger", "Retrigger", 0, 1, 0, none, linear, retriggerModes, "Whether a new note starts the wave again or carries it on." };
    t[glideMode]  = { "glideMode", "Glide", 0, 2, 1, none, linear, glideModes, "Legato bends overlapping notes, always also slides into separate ones." };
    t[glideTime]  = { "glideTime", "Glide time", 1, 5000, 80, milliseconds, logarithmic, {}, "How long a glide takes." };
    t[glideCurve] = { "glideCurve", "Glide curve", -100, 100, 0, percent, linear, {}, "Moves the pitch late below zero and early above it." };
    t[keepLevel]  = { "keepLevel", "Even loudness", 0, 100, 30, percent, linear, {}, "Raises low notes and lowers high ones, so a line sounds equally loud." };
    t[level]      = { "level", "Level", -60, 12, -3, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
