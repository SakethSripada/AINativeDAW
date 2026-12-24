#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::epiano
{
enum Parameter : std::size_t
{
    model, hardness, bell, wear,
    pickupPosition, pickupDistance,
    decay, damper, damperNoise, keyNoise,
    velocity, touch,
    drive, bass, treble,
    tremolo, tremoloRate, tremoloDepth, width,
    transpose, tune, stretch, voices, level,
    numParameters
};

enum class Model { tine, reed };
enum class Tremolo { off, mono, stereo };

inline constexpr std::string_view models[] { "Tine", "Reed" };
inline constexpr std::string_view tremolos[] { "Off", "Mono", "Stereo" };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[model]          = { "model", "Model", 0, 1, 0, none, linear, models, "Tine is round with a bell in its attack, reed is hollow and barks sooner." };
    t[hardness]       = { "hardness", "Hammer", 0, 100, 50, percent, linear, {}, "Soft hammers give a round start, hard ones a bright one." };
    t[bell]           = { "bell", "Bell", 0, 100, 50, percent, linear, {}, "The high ring in the first moments of a note." };
    t[wear]           = { "wear", "Wear", 0, 100, 15, percent, linear, {}, "How much keys differ in tuning, tone and level, as on an instrument with a past." };
    t[pickupPosition] = { "pickupPosition", "Position", 0, 100, 45, percent, linear, {}, "Where the pickup points. In the middle, at 0, the octave is louder than the note; further off it gets rounder." };
    t[pickupDistance] = { "pickupDistance", "Distance", 0, 100, 50, percent, linear, {}, "A close pickup growls and barks at hard notes, a distant one stays clean." };
    t[decay]          = { "decay", "Decay", 25, 400, 100, percent, logarithmic, {}, "How long held notes ring, beside the real instrument." };
    t[damper]         = { "damper", "Damper", 30, 3000, 130, milliseconds, logarithmic, {}, "How long a note takes to stop once its key is let go." };
    t[damperNoise]    = { "damperNoise", "Damper noise", 0, 100, 30, percent, linear, {}, "The soft thud of the felt when a key is let go." };
    t[keyNoise]       = { "keyNoise", "Key noise", 0, 100, 25, percent, linear, {}, "The knock of key and hammer at the start of a note." };
    t[velocity]       = { "velocity", "Dynamics", 0, 100, 80, percent, linear, {}, "How much softer, and so rounder, a gentle touch is." };
    t[touch]          = { "touch", "Touch", -100, 100, 0, percent, linear, {}, "Below 0 it takes a firm hand to bark, above 0 it barks early." };
    t[drive]          = { "drive", "Drive", 0, 36, 0, decibels, linear, {}, "Pushes the amplifier into warm distortion at much the same level." };
    t[bass]           = { "bass", "Bass", -15, 15, 0, decibels, linear, {}, "Level of the lows, below 250 Hz." };
    t[treble]         = { "treble", "Treble", -15, 15, 0, decibels, linear, {}, "Level of the highs, above 2 kHz." };
    t[tremolo]        = { "tremolo", "Tremolo", 0, 2, 0, none, linear, tremolos, "Mono swells and fades, stereo moves from side to side." };
    t[tremoloRate]    = { "tremoloRate", "Tremolo rate", 0.2f, 12, 5, hertz, logarithmic, {}, "How fast the tremolo goes." };
    t[tremoloDepth]   = { "tremoloDepth", "Tremolo depth", 0, 100, 50, percent, linear, {}, "How far it goes." };
    t[width]          = { "width", "Width", 0, 100, 0, percent, linear, {}, "Spreads the keys from left to right." };
    t[transpose]      = { "transpose", "Transpose", -24, 24, 0, semitones, linear, {}, "Shifts the pitch by semitones, with the tone of the keys played." };
    t[tune]           = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[stretch]        = { "stretch", "Stretch", 0, 100, 0, percent, linear, {}, "Tunes low keys a little flat and high ones sharp, as piano tuners do." };
    t[voices]         = { "voices", "Voices", 1, 48, 32, none, linear, {}, "The most notes that ring at once." };
    t[level]          = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
