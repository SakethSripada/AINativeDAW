#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::organ
{
constexpr int numDrawbars = 9;

enum Parameter : std::size_t
{
    drawbars,                                           // nine, from the lowest
    percussion = drawbars + numDrawbars, percussionLevel, percussionDecay,
    click, leakage, foldback,
    vibrato, vibratoRate,
    drive, bass, treble,
    velocity, transpose, tune, voices, level,
    numParameters
};

enum class Percussion { off, second, third };

inline constexpr std::string_view percussions[] { "Off", "Second", "Third" };
inline constexpr std::string_view vibratos[] { "Off", "Vibrato 1", "Vibrato 2", "Vibrato 3", "Chorus 1", "Chorus 2", "Chorus 3" };
inline constexpr std::string_view offOnNames[] { "Off", "On" };

/** Semitones from the key to what each drawbar plays. */
inline constexpr std::array<int, numDrawbars> drawbarSteps { -12, 7, 0, 12, 19, 24, 28, 31, 36 };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[drawbars + 0] = { "drawbar1", "16'", 0, 8, 8, none, linear, {}, "Loudness of the octave below the key. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 1] = { "drawbar2", "5 1/3'", 0, 8, 8, none, linear, {}, "Loudness of the fifth above the key. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 2] = { "drawbar3", "8'", 0, 8, 8, none, linear, {}, "Loudness of the note itself. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 3] = { "drawbar4", "4'", 0, 8, 0, none, linear, {}, "Loudness of the second overtone, an octave up. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 4] = { "drawbar5", "2 2/3'", 0, 8, 0, none, linear, {}, "Loudness of the third overtone, a twelfth up. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 5] = { "drawbar6", "2'", 0, 8, 0, none, linear, {}, "Loudness of the fourth overtone, two octaves up. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 6] = { "drawbar7", "1 3/5'", 0, 8, 0, none, linear, {}, "Loudness of the fifth overtone, a third above two octaves. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 7] = { "drawbar8", "1 1/3'", 0, 8, 0, none, linear, {}, "Loudness of the sixth overtone, a fifth above two octaves. From 0, silent, to 8, each step 3 dB louder." };
    t[drawbars + 8] = { "drawbar9", "1'", 0, 8, 0, none, linear, {}, "Loudness of the eighth overtone, three octaves up. From 0, silent, to 8, each step 3 dB louder." };

    t[percussion]      = { "percussion", "Percussion", 0, 2, 0, none, linear, percussions, "A knock on the second or third overtone when a key is struck while no other is held." };
    t[percussionLevel] = { "percussionLevel", "Percussion level", 0, 100, 60, percent, linear, {}, "How loud the percussion is." };
    t[percussionDecay] = { "percussionDecay", "Percussion decay", 80, 3000, 350, milliseconds, logarithmic, {}, "How long the percussion takes to die away." };
    t[click]           = { "click", "Key Click", 0, 100, 40, percent, linear, {}, "The noise of nine contacts under each key, which close one after the other." };
    t[leakage]         = { "leakage", "Leakage", 0, 100, 20, percent, linear, {}, "What the pickups hear of the other wheels: a faint wash behind the notes." };
    t[foldback]        = { "foldback", "Foldback", 0, 1, 1, none, linear, offOnNames, "Repeats the highest and lowest octave where the instrument runs out of wheels, as the real one does." };
    t[vibrato]         = { "vibrato", "Vibrato", 0, 6, 0, none, linear, vibratos, "Vibrato moves the pitch, more with each number. Chorus mixes it with the still sound." };
    t[vibratoRate]     = { "vibratoRate", "Vibrato rate", 3, 10, 6.9f, hertz, logarithmic, {}, "Speed of vibrato and chorus." };
    t[drive]           = { "drive", "Drive", 0, 36, 3, decibels, linear, {}, "Pushes the tubes of the amplifier, up to a growl." };
    t[bass]            = { "bass", "Bass", -15, 15, 0, decibels, linear, {}, "Level of the lows, below 250 Hz." };
    t[treble]          = { "treble", "Treble", -15, 15, 0, decibels, linear, {}, "Level of the highs, above 2 kHz." };
    t[velocity]        = { "velocity", "Dynamics", 0, 100, 40, percent, linear, {}, "How much softer a gentle touch is. The real one has none." };
    t[transpose]       = { "transpose", "Transpose", -24, 24, 0, semitones, linear, {}, "Shifts the keys by semitones." };
    t[tune]            = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning, as if the motor ran faster or slower." };
    t[voices]          = { "voices", "Voices", 1, 48, 32, none, linear, {}, "The most keys that sound at once." };
    t[level]           = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
