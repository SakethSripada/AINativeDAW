#include "Pitch.h"
#include <algorithm>
#include <array>
#include <cctype>

namespace daw::notation
{
namespace
{
constexpr std::array<std::string_view, 12> names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

struct Quality
{
    std::string_view name;
    std::vector<int> intervals;
};

const std::vector<Quality>& qualities()
{
    static const std::vector<Quality> all
    {
        { "", { 0, 4, 7 } },            { "maj", { 0, 4, 7 } },             { "m", { 0, 3, 7 } },
        { "7", { 0, 4, 7, 10 } },       { "maj7", { 0, 4, 7, 11 } },        { "m7", { 0, 3, 7, 10 } },
        { "9", { 0, 4, 7, 10, 14 } },   { "maj9", { 0, 4, 7, 11, 14 } },    { "m9", { 0, 3, 7, 10, 14 } },
        { "11", { 0, 4, 7, 10, 14, 17 } }, { "m11", { 0, 3, 7, 10, 14, 17 } }, { "13", { 0, 4, 7, 10, 14, 21 } },
        { "6", { 0, 4, 7, 9 } },        { "m6", { 0, 3, 7, 9 } },           { "mmaj7", { 0, 3, 7, 11 } },
        { "add9", { 0, 4, 7, 14 } },    { "madd9", { 0, 3, 7, 14 } },       { "5", { 0, 7 } },
        { "sus2", { 0, 2, 7 } },        { "sus4", { 0, 5, 7 } },            { "7sus4", { 0, 5, 7, 10 } },
        { "dim", { 0, 3, 6 } },         { "dim7", { 0, 3, 6, 9 } },         { "m7b5", { 0, 3, 6, 10 } },
        { "aug", { 0, 4, 8 } }
    };
    return all;
}

std::size_t letterLength (std::string_view text)
{
    if (text.empty() || text[0] < 'A' || text[0] > 'G')
        return 0;

    return text.size() > 1 && (text[1] == '#' || text[1] == 'b') ? 2 : 1;
}
}

Result<int> parsePitch (std::string_view text)
{
    const auto letters = letterLength (text);
    auto octaveText = text.substr (std::min (letters, text.size()));
    const bool negative = ! octaveText.empty() && octaveText[0] == '-';

    if (negative)
        octaveText.remove_prefix (1);

    if (letters == 0 || octaveText.size() != 1 || ! std::isdigit ((unsigned char) octaveText[0]))
        return Error { "'" + std::string (text) + "' is not a pitch; write C#4 (C4 is middle C)" };

    constexpr std::array<int, 7> semitones { 9, 11, 0, 2, 4, 5, 7 };
    const int accidental = letters < 2 ? 0 : text[1] == '#' ? 1 : -1;
    const int octave = (octaveText[0] - '0') * (negative ? -1 : 1);
    const int note = semitones[(std::size_t) (text[0] - 'A')] + accidental + 12 * (octave + 1);

    if (note < 0 || note > 127)
        return Error { "'" + std::string (text) + "' is outside C-1..G9" };

    return note;
}

std::string printPitch (int note)
{
    return std::string (names[(std::size_t) (note % 12)]) + std::to_string (note / 12 - 1);
}

Result<std::vector<int>> parseChord (std::string_view text)
{
    const auto unknown = [&]
    {
        std::string list;
        for (auto& q : qualities())
            if (! q.name.empty())
                list += (list.empty() ? "" : " ") + std::string (q.name);

        return Error { "unknown chord '" + std::string (text) + "'; write {F#m9} or {C/E,o4}. Qualities: " + list };
    };

    auto symbol = text;
    std::string octave = "3";

    if (const auto comma = symbol.find (",o"); comma != std::string_view::npos)
    {
        octave = std::string (symbol.substr (comma + 2));
        symbol = symbol.substr (0, comma);
    }

    std::string_view bass;

    if (const auto slash = symbol.find ('/'); slash != std::string_view::npos)
    {
        bass = symbol.substr (slash + 1);
        symbol = symbol.substr (0, slash);
    }

    const auto letters = letterLength (symbol);
    if (letters == 0) return unknown();
    const auto root = parsePitch (std::string (symbol.substr (0, letters)) + octave);
    if (! root) return root.error();

    for (auto& quality : qualities())
    {
        if (quality.name != symbol.substr (letters))
            continue;

        std::vector<int> pitches;

        if (! bass.empty())
        {
            const auto note = parsePitch (std::string (bass) + octave);
            if (! note) return unknown();
            pitches.push_back (*note > *root ? *note - 12 : *note);
        }

        for (int interval : quality.intervals)
            pitches.push_back (*root + interval);

        if (pitches.front() < 0 || pitches.back() > 127)
            return Error { "chord '" + std::string (text) + "' goes outside C-1..G9" };

        return pitches;
    }

    return unknown();
}
}
