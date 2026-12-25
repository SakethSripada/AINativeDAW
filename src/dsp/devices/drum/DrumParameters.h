#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace daw::dsp::drum
{
enum Parameter : std::size_t
{
    model, mode, transpose, tune,
    length, snap, body, noise, brightness, drive,
    velocity, variation, width, pan, level,
    numParameters
};

/** Projects know them by their number, so new ones go to the end. */
enum class Model
{
    kick, snare, clap, closedHat, openHat, rim, tom, perc, cowbell,
    boomKick, punchKick, acousticKick, machineSnare, crackSnare, looseSnare, bigClap, snap,
    noiseClosedHat, noiseOpenHat, ringingClosedHat, ringingOpenHat, shaker, tambourine, ride, crash
};

/** What kind of drum a model is, in the order that they are shown. */
enum class Family { kick, snare, clap, closedHat, openHat, rim, tom, perc, cowbell, shaker, ride, crash };
enum class PlayMode { oneShot, gate };

inline constexpr std::string_view models[] { "Kick", "Snare", "Clap", "Closed hat", "Open hat", "Rim", "Tom", "Perc", "Cowbell",
    "Boom kick", "Punch kick", "Acoustic kick", "Machine snare", "Crack snare", "Loose snare", "Big clap", "Finger snap",
    "Noise closed hat", "Noise open hat", "Ringing closed hat", "Ringing open hat", "Shaker", "Tambourine", "Ride", "Crash" };

/** The Family of each. */
inline constexpr int families[] { 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 1, 1, 1, 2, 2, 3, 4, 3, 4, 9, 9, 10, 11 };
static_assert (std::size (models) == (std::size_t) Model::crash + 1 && std::size (families) == std::size (models));
inline constexpr std::string_view playModes[] { "One-shot", "Gate" };

/** Every model sounds right with everything else at its default, so the settings that shape
    the sound are relative to the model rather than absolute times and frequencies. */
inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[model]      = ParameterInfo { "model", "Sound", 0, (float) std::size (models) - 1, 0, none, linear, models, "Which drum it is." }.groupedBy (families);
    t[mode]       = { "mode", "Mode", 0, 1, 0, none, linear, playModes, "One-shot rings out, gate stops with the note." };
    t[transpose]  = { "transpose", "Transpose", -24, 24, 0, semitones, linear, {}, "Shifts the pitch. C4 plays the drum at its natural pitch." };
    t[tune]       = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[length]     = { "length", "Length", 10, 1000, 100, percent, logarithmic, {}, "How long the drum rings, compared with its natural length." };
    t[snap]       = { "snap", "Snap", 0, 100, 50, percent, linear, {}, "How hard the start of the hit is." };
    t[body]       = { "body", "Body", 0, 100, 50, percent, linear, {}, "The level of the pitched part: skin, shell or metal." };
    t[noise]      = { "noise", "Noise", 0, 100, 50, percent, linear, {}, "The level of the hiss: snare wires, hands or sizzle." };
    t[brightness] = { "brightness", "Brightness", -100, 100, 0, percent, linear, {}, "Darker below zero, brighter above it." };
    t[drive]      = { "drive", "Drive", 0, 36, 0, decibels, linear, {}, "Distorts the sound at much the same peak level. Zero is clean." };
    t[velocity]   = { "velocity", "Velocity", 0, 100, 60, percent, linear, {}, "How much softer notes play quieter and duller." };
    t[variation]  = { "variation", "Variation", 0, 100, 0, percent, linear, {}, "Makes each hit slightly different, as a player would. Zero repeats exactly." };
    t[width]      = { "width", "Width", 0, 100, 40, percent, linear, {}, "How far the noise and metal spread to the sides. Drum skins stay in the middle." };
    t[pan]        = { "pan", "Pan", -100, 100, 0, percent, linear, {}, "Left or right." };
    t[level]      = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
