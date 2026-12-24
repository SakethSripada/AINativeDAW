#pragma once

#include "dsp/devices/CommonParameters.h"

namespace daw::dsp::vocoder
{
enum Parameter
{
    engine, source, wave, octave, detune, noise, idle, glide,
    bands, low, high, attack, release, shift, whiten, freeze, consonants,
    mix, output, bypass, count
};

enum Engine { bandEngine, mouthEngine };
enum Source { builtIn, sidechain };
enum Wave { saw, square, pulse };
enum Idle { silence, root, fifth, chord };

inline constexpr std::string_view engines[] { "Bands", "Mouth" };
inline constexpr std::string_view sources[] { "Built-in Synth", "Sidechain" };
inline constexpr std::string_view waves[] { "Saw", "Square", "Pulse" };
inline constexpr std::string_view idles[] { "Silence", "Root", "Fifth", "Chord" };

inline constexpr int fewestBands = 8, mostBands = 40;

inline constexpr ParameterInfo table[]
{
    common::choice ("engine", "Engine", engines, bandEngine,
                    "Bands is the classic robot with a filter for each band. Mouth gives the sound a mouth of its own, like a talk box, and takes 16 ms.", false),
    common::choice ("source", "Sound", sources, builtIn, "What speaks: a synth played by notes, or the track routed to the sidechain."),
    common::choice ("wave", "Wave", waves, saw, "Wave of the built-in synth."),
    { "octave", "Octave", -3, 3, 0, Unit::none, Scale::linear, {}, "Moves the built-in synth up or down. Whole numbers." },
    { "detune", "Detune", 0, 50, 8, Unit::cents, Scale::linear, {}, "Spreads three copies of each note, for a wide, moving sound." },
    { "noise", "Noise", 0, 100, 5, Unit::percent, Scale::linear, {}, "How much of the sound is noise. All of it whispers." },
    common::choice ("idle", "Without Notes", idles, chord,
                    "What the built-in synth plays until the first note arrives: nothing, or a note, a fifth or a chord on the root of the song's key."),
    { "glide", "Glide", 0, 500, 0, Unit::milliseconds, Scale::linear, {}, "Time to slide from the last note to a new one." },
    { "bands", "Bands", fewestBands, mostBands, 24, Unit::none, Scale::linear, {}, "Few sound like an old robot, many are easy to understand. Whole numbers." },
    { "low", "Low", 50, 400, 90, Unit::hertz, Scale::logarithmic, {}, "Middle of the lowest band." },
    { "high", "High", 3000, 14000, 9000, Unit::hertz, Scale::logarithmic, {}, "Middle of the highest band." },
    { "attack", "Attack", 0.5f, 50, 3, Unit::milliseconds, Scale::logarithmic, {}, "How fast the sound follows the voice as it gets louder." },
    { "release", "Release", 5, 500, 35, Unit::milliseconds, Scale::logarithmic, {}, "How fast it follows as the voice gets softer. Long smears words into pads." },
    { "shift", "Shift", -12, 12, 0, Unit::semitones, Scale::linear, {}, "Makes the speaker sound bigger or smaller." },
    { "whiten", "Even Out", 0, 100, 70, Unit::percent, Scale::linear, {}, "Lifts what is weak in the played sound, so that dull sounds speak clearly too. For Bands." },
    common::toggle ("freeze", "Freeze", false, "Holds the vowel of this moment."),
    { "consonants", "Consonants", 0, 100, 50, Unit::percent, Scale::linear, {}, "Adds the voice's own S, T and K. This decides whether words are understood." },
    common::mix,
    common::output,
    common::bypass
};

static_assert (std::size (table) == count);
}
