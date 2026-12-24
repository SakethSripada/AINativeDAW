#pragma once

#include "dsp/control/KeySetting.h"
#include "dsp/pitch/SungInput.h"

namespace daw::dsp::tune
{
enum Parameter
{
    follow, root, scale,
    firstNote, lastNote = firstNote + 11,
    played, retune, amount, humanize, flex,
    engine, range, transpose, formant, reference,
    vibrato, vibratoRate, vibratoDelay,
    mix, output, bypass, count
};

enum Engine { naturalEngine, liveEngine };

inline constexpr std::string_view playedNames[] { "Ignore", "Any Octave", "Exact" };
inline constexpr std::string_view engineNames[] { "Natural", "Live" };

constexpr ParameterInfo ownScale()
{
    auto p = keysetting::scale;
    p.defaultValue = (float) (keysetting::numScales - 1);           // chromatic is never wrong
    p.description = "The notes to tune to when Song Key is off or the song has no key.";
    return p;
}

constexpr ParameterInfo note (std::string_view id, std::string_view name)
{
    return common::toggle (id, name, true, "Whether the voice may be drawn to this note. Only notes of the key count.");
}

inline constexpr ParameterInfo table[]
{
    keysetting::follow,
    keysetting::root,
    ownScale(),
    note ("noteC", "C"), note ("noteCs", "C#"), note ("noteD", "D"), note ("noteDs", "D#"), note ("noteE", "E"), note ("noteF", "F"),
    note ("noteFs", "F#"), note ("noteG", "G"), note ("noteGs", "G#"), note ("noteA", "A"), note ("noteAs", "A#"), note ("noteB", "B"),
    common::choice ("played", "Played Notes", playedNames, 1,
                    "What held notes do: Any Octave tunes to the nearest of them, Exact makes the voice sing the last one, even far away."),
    { "retune", "Retune", 0, 400, 25, Unit::milliseconds, Scale::linear, {},
      "How fast the pitch moves to the note. 0 is the hard, stepped effect; 20 to 60 ms stays natural; more only helps long notes." },
    { "amount", "Amount", 0, 100, 100, Unit::percent, Scale::linear, {}, "How much of the way to the note the pitch moves." },
    { "humanize", "Humanize", 0, 100, 0, Unit::percent, Scale::linear, {},
      "Corrects held notes more slowly than short ones, so that their vibrato and small movements stay." },
    { "flex", "Flex", 0, 50, 0, Unit::cents, Scale::linear, {}, "Leaves the pitch alone while it is this close to the note." },
    common::choice ("engine", "Engine", engineNames, naturalEngine,
                    "Natural keeps the vowels and takes up to 30 ms. Live takes about 10 ms, for singing through it, and moves the vowels with the pitch.", false),
    common::choice ("range", "Range", SungInput::rangeNames, 0,
                    "Which pitches to expect. A higher range takes less time and makes fewer mistakes.", false),
    { "transpose", "Transpose", -24, 24, 0, Unit::semitones, Scale::linear, {}, "Moves the whole voice up or down." },
    { "formant", "Formant", -12, 12, 0, Unit::semitones, Scale::linear, {},
      "Makes the singer sound bigger or smaller without changing the pitch. Works with the Natural engine." },
    { "reference", "Reference", 415, 466, 440, Unit::hertz, Scale::linear, {}, "The pitch of the A above middle C that the song is tuned to." },
    { "vibrato", "Vibrato", 0, 100, 0, Unit::cents, Scale::linear, {}, "Adds a vibrato of this depth." },
    { "vibratoRate", "Vibrato Rate", 3, 8, 5.5f, Unit::hertz, Scale::linear, {}, "Speed of the added vibrato." },
    { "vibratoDelay", "Vibrato Delay", 0, 1000, 300, Unit::milliseconds, Scale::linear, {}, "How long a note is held before the vibrato begins." },
    common::mix,
    common::output,
    common::bypass
};

static_assert (std::size (table) == count);
}
