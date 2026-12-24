#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace daw::sampled::instrument
{
enum Parameter : std::size_t
{
    dynamics, start, attack, release, tone,
    transpose, tune, vibrato, vibratoRate,
    voicing, glideTime, humanise,
    c1, c2, c3, c4, c5, c6, c7, c8,
    voices, pan, level,
    numParameters
};

enum class Voicing { poly, mono, legato };
inline constexpr std::string_view voicings[] { "Poly", "Mono", "Legato" };

inline constexpr std::size_t numControls = c8 - c1 + 1;

inline constexpr auto parameterTable = []
{
    using enum dsp::Unit;
    using enum dsp::Scale;
    std::array<dsp::ParameterInfo, numParameters> t {};

    t[dynamics]    = { "dynamics", "Dynamics", 0, 200, 100, percent, linear, {}, "How much soft and hard notes differ. At zero every note is played equally firmly." };
    t[start]       = { "start", "Start", 0, 200, 0, milliseconds, linear, {}, "Skips the beginning of each recording, which softens or removes the strike." };
    t[attack]      = { "attack", "Attack", 0, 2000, 0, milliseconds, linear, {}, "Fades new notes in instead of starting them at once." };
    t[release]     = { "releaseScale", "Release", 0.1f, 10, 1, ratio, logarithmic, {}, "How long notes ring after they end, compared with the original instrument." };
    t[tone]        = { "tone", "Tone", -100, 100, 0, percent, linear, {}, "Darker to the left, brighter to the right." };
    t[transpose]   = { "transpose", "Transpose", -48, 48, 0, semitones, linear, {}, "Plays other keys, so the instrument keeps its natural sound." };
    t[tune]        = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[vibrato]     = { "vibrato", "Vibrato", 0, 100, 0, percent, linear, {}, "Makes held notes waver in pitch, starting a moment after the note." };
    t[vibratoRate] = { "vibratoRate", "Vibrato rate", 3, 8, 5.5f, hertz, linear, {}, "How fast the vibrato is." };
    t[voicing]     = { "voiceMode", "Voices", 0, 2, 0, none, linear, voicings, "Mono plays one note at a time; legato also slides to the next one without striking it again." };
    t[glideTime]   = { "glideTime", "Glide time", 0, 1000, 60, milliseconds, linear, {}, "How long mono and legato take to slide between notes that overlap." };
    t[humanise]    = dsp::ParameterInfo { "humanise", "Humanise", 0, 100, 20, percent, linear, {}, "Makes each note slightly different in pitch and loudness, as a player would." }.storedAs ("humanise");

    constexpr std::string_view ids[] { "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" };
    constexpr std::string_view names[] { "Control 1", "Control 2", "Control 3", "Control 4", "Control 5", "Control 6", "Control 7", "Control 8" };
    for (std::size_t i = 0; i < numControls; ++i)
        t[c1 + i]  = { ids[i], names[i], -100, 100, 0, percent, linear, {}, "Turns one of the sound's own controls, such as a microphone, up or down from where it starts." };

    t[voices]      = { "voices", "Polyphony", 8, 256, 64, none, linear, {}, "How many recordings can sound at once. The oldest stop first.", false };
    t[pan]         = { "pan", "Pan", -100, 100, 0, percent, linear, {}, "Left or right." };
    t[level]       = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();
}
