#pragma once

#include "dsp/control/KeySetting.h"
#include "dsp/devices/LabelText.h"
#include "dsp/pitch/SungInput.h"

namespace daw::dsp::harmony
{
inline constexpr std::size_t numVoices = 4;

enum Global
{
    mode, follow, root, scale, retune, amount, loosen, consonants, range, lead, output, bypass, numGlobals
};

/** The settings that each voice has, after the global ones. */
enum Voice { on, interval, level, pan, formant, detune, delay, numPerVoice };

enum Mode { steps, semitones, played };

inline constexpr std::size_t count = numGlobals + numVoices * numPerVoice;
constexpr std::size_t indexOf (std::size_t voice, Voice v)   { return numGlobals + voice * numPerVoice + v; }

inline constexpr std::string_view modes[] { "Scale Steps", "Semitones", "Played Notes" };

inline constexpr ParameterInfo globals[]
{
    common::choice ("mode", "Mode", modes, steps,
                    "What the voices sing: steps of the key above or below the singer, fixed semitones, or the notes that are held."),
    keysetting::follow,
    keysetting::root,
    keysetting::scale,
    { "retune", "Retune", 0, 400, 40, Unit::milliseconds, Scale::linear, {},
      "How fast the voices settle on their notes. 0 sounds like a machine, more keeps the singer's movement." },
    { "amount", "Tuning", 0, 100, 100, Unit::percent, Scale::linear, {}, "How exactly the voices hit their notes, whatever the singer does." },
    { "loosen", "Loosen", 0, 100, 25, Unit::percent, Scale::linear, {}, "Lets each voice wander a little in time and pitch, like a person." },
    { "consonants", "Consonants", 0, 100, 40, Unit::percent, Scale::linear, {},
      "How loud the voices speak consonants and breath. Less keeps the S sounds from piling up." },
    common::choice ("range", "Range", SungInput::rangeNames, 0, "Which pitches the singer sings. A higher range takes less time and makes fewer mistakes.", false),
    { "lead", "Lead", -60, 6, 0, Unit::decibels, Scale::linear, {}, "Level of the singer. Silent at the minimum." },
    common::output,
    common::bypass
};

static_assert (std::size (globals) == numGlobals);

struct Start { bool isOn; float interval, level, pan, delay; };
inline constexpr Start starts[numVoices] { { true, 2, -7, -45, 12 }, { true, 4, -9, 45, 18 }, { false, -3, -9, -70, 24 }, { false, 7, -12, 70, 30 } };

struct Names
{
    std::array<LabelText, numVoices * numPerVoice> ids, names;

    constexpr Names()
    {
        constexpr std::string_view id[] { ".on", ".interval", ".level", ".pan", ".formant", ".detune", ".delay" };
        constexpr std::string_view name[] { " On", " Interval", " Level", " Pan", " Formant", " Detune", " Delay" };

        for (std::size_t v = 0; v < numVoices; ++v)
            for (std::size_t i = 0; i < numPerVoice; ++i)
            {
                ids[v * numPerVoice + i].add ("voice").add ((int) v + 1).add (id[i]);
                names[v * numPerVoice + i].add ("Voice ").add ((int) v + 1).add (name[i]);
            }
    }
};

inline constexpr Names names {};

constexpr std::array<ParameterInfo, count> makeTable()
{
    std::array<ParameterInfo, count> all {};
    std::copy (std::begin (globals), std::end (globals), all.begin());

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        const auto& start = starts[v];
        const ParameterInfo own[]
        {
            common::toggle ({}, {}, start.isOn, "Whether this voice sings. With Played Notes, held notes go to the voices that are on."),
            { {}, {}, -24, 24, start.interval, Unit::none, Scale::linear, {},
              "Distance from the singer: in Scale Steps 2 is a third and 4 a fifth above, in Semitones 12 is an octave. Whole numbers." },
            { {}, {}, -60, 6, start.level, Unit::decibels, Scale::linear, {}, "Level of this voice." },
            { {}, {}, -100, 100, start.pan, Unit::percent, Scale::linear, {}, "Where this voice stands, from left to right." },
            { {}, {}, -12, 12, 0, Unit::semitones, Scale::linear, {}, "Makes this singer sound bigger or smaller." },
            { {}, {}, -50, 50, 0, Unit::cents, Scale::linear, {}, "Tunes this voice a little higher or lower." },
            { {}, {}, 0, 50, start.delay, Unit::milliseconds, Scale::linear, {}, "How much later than the singer this voice comes in." }
        };

        static_assert (std::size (own) == numPerVoice);

        for (std::size_t i = 0; i < numPerVoice; ++i)
        {
            auto& p = all[numGlobals + v * numPerVoice + i] = own[i];
            p.id = names.ids[v * numPerVoice + i].view();
            p.name = names.names[v * numPerVoice + i].view();
        }
    }

    return all;
}

inline constexpr std::array<ParameterInfo, count> table = makeTable();
}
