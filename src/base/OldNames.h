#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <utility>

/** Commands, settings, values and devices once had British names. Scripts, presets and people still use
    them, so whoever looks up a name that isn't known tries again with currentName(). Lists and replies
    only ever have the new ones. What projects are saved with is another matter: see
    dsp::ParameterInfo::storedAs. */
namespace daw
{
inline constexpr std::pair<std::string_view, std::string_view> oldWords[]
{
    { "centre", "center" }, { "colour", "color" }, { "equaliser", "equalizer" }, { "humanise", "humanize" }, { "inwards", "inward" },
    { "licence", "license" }, { "normalise", "normalize" }, { "outwards", "outward" }, { "quantise", "quantize" }, { "theatre", "theater" }
};

/** For the places that name an old spelling themselves. tools/spelling leaves what stands in it alone. */
constexpr const char* formerly (const char* name)       { return name; }

/** "notes.quantise" is notes.quantize now, and "Theatre organ" is Theater organ. Everything else stays as it is. */
inline std::string currentName (std::string_view name)
{
    const auto isLetter = [] (char c) { return std::isalpha ((unsigned char) c) != 0; };
    const auto lower = [] (char c) { return (char) std::tolower ((unsigned char) c); };
    std::string result;

    for (std::size_t at = 0; at < name.size();)
    {
        auto end = at;
        while (end < name.size() && isLetter (name[end])) ++end;

        std::string word (name.substr (at, end - at)), small;
        for (const char c : word) small += lower (c);

        for (auto& [old, current] : oldWords)
            if (small == old)
            {
                const char first = word.front();
                word = current;
                if (first != lower (first)) word.front() = (char) std::toupper ((unsigned char) word.front());
            }

        result += word;
        for (at = end; at < name.size() && ! isLetter (name[at]); ++at) result += name[at];
    }

    return result;
}
}
