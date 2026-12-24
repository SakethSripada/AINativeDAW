#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::mallet
{
enum Parameter : std::size_t
{
    model, hardness, position, noise,
    decay, tone, stiffness, body,
    ring, release,
    motorRate, motorDepth,
    velocity, touch, width,
    transpose, tune, voices, level,
    numParameters
};

inline constexpr std::string_view modelNames[]
{
    "Marimba", "Vibraphone", "Xylophone", "Glockenspiel", "Kalimba", "Music Box", "Tubular Bells", "Church Bell", "Glass", "Steel Drum",
    "Harp", "Nylon String", "Steel String", "Long Zither", "Plucked Violin"
};

inline constexpr std::string_view offOnNames[] { "Off", "On" };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[model]      = { "model", "Model", 0, (float) std::size (modelNames) - 1, 0, none, linear, modelNames, "What is struck or plucked. A new one plays from the next note." };
    t[hardness]   = { "hardness", "Hardness", 0, 100, 50, percent, linear, {}, "Of the mallet, or of the finger or pick on a string. Hard ones are bright." };
    t[position]   = { "position", "Position", 0, 100, 40, percent, linear, {}, "Where it is struck, from the middle to the end. Strings get thin and sharp close to the end." };
    t[noise]      = { "noise", "Noise", 0, 100, 30, percent, linear, {}, "The knock of the mallet, or the scrape of the finger." };
    t[decay]      = { "decay", "Decay", 10, 1000, 100, percent, logarithmic, {}, "How long notes ring, beside the real instrument." };
    t[tone]       = { "tone", "Tone", 0, 100, 50, percent, linear, {}, "How long the overtones last: wooden and dull at 0, glassy and bright at 100." };
    t[stiffness]  = { "stiffness", "Stiffness", 0, 100, 50, percent, linear, {}, "Moves the overtones apart, from in tune toward a bell." };
    t[body]       = { "body", "Body", 0, 100, 50, percent, linear, {}, "The box, frame or tubes that the instrument is built on." };
    t[ring]       = { "ring", "Let Ring", 0, 1, 1, none, linear, offOnNames, "Notes go on after their keys are let go, as with the pedal down." };
    t[release]    = { "release", "Release", 10, 5000, 250, milliseconds, logarithmic, {}, "How long a note takes to stop when its key is let go and it isn't let ring." };
    t[motorRate]  = { "motorRate", "Motor rate", 0.2f, 14, 4.5f, hertz, logarithmic, {}, "Speed of the fans over the tubes of a vibraphone." };
    t[motorDepth] = { "motorDepth", "Motor depth", 0, 100, 0, percent, linear, {}, "How far they open and close. It moves the note more than its overtones." };
    t[velocity]   = { "velocity", "Dynamics", 0, 100, 80, percent, linear, {}, "How much quieter a gentle touch is." };
    t[touch]      = { "touch", "Touch", -100, 100, 0, percent, linear, {}, "Below 0 it takes a firm hand to play loud, above 0 it is loud early." };
    t[width]      = { "width", "Width", 0, 100, 40, percent, linear, {}, "Spreads the keys from left to right." };
    t[transpose]  = { "transpose", "Transpose", -24, 24, 0, semitones, linear, {}, "Shifts the pitch by semitones." };
    t[tune]       = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[voices]     = { "voices", "Voices", 1, 48, 24, none, linear, {}, "The most notes that ring at once." };
    t[level]      = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
