#include "dsp/devices/fm/FmAlgorithms.h"
#include <algorithm>
#include <cctype>

namespace daw::dsp::fm
{
namespace
{
namespace p = parameter;

constexpr float usualAmount = 35, usualFeedback = 25;

constexpr Algorithm list[]
{
    { "One pair",               "21",                       "1",        "2" },
    { "Two pairs",              "21 43",                    "13",       "4" },
    { "Three pairs",            "21 43 65",                 "135",      "6" },
    { "Four pairs",             "21 43 65 87",              "1357",     "8" },
    { "Stack of three",         "21 32",                    "1",        "3" },
    { "Stack of four",          "21 32 43",                 "1",        "4" },
    { "Stack of six",           "21 32 43 54 65",           "1",        "6" },
    { "Two stacks of three",    "21 32 54 65",              "14",       "6" },
    { "Stack and pair",         "21 43 54 65",              "13",       "6" },
    { "Two into one",           "21 31",                    "1",        "3" },
    { "Three into one",         "21 31 41",                 "1",        "4" },
    { "Fork into one",          "21 31 42 53",              "1",        "5" },
    { "Diamond",                "21 31 42 43",              "1",        "4" },
    { "One into two",           "31 32",                    "12",       "3" },
    { "One into three",         "41 42 43",                 "123",      "4" },
    { "One into five",          "61 62 63 64 65",           "12345",    "6" },
    { "Pair and one into three", "21 63 64 65",             "1345",     "6" },
    { "Pair and four alone",    "21",                       "13456",    "2" },
    { "Circle of two",          "21 12",                    "1",        "" },
    { "Circle of three",        "21 32 13",                 "1",        "" },
    { "All alone",              "",                         "12345678", "" }
};

char digitOf (int index)        { return (char) ('1' + index); }

/** One that is off or silent starts at the usual amount. */
float kept (float now, float usual)     { return now > 0.0f ? now : usual; }
}

std::span<const Algorithm> algorithms()             { return list; }

bool Algorithm::isLinked (int to, int by) const
{
    const char pair[] { digitOf (by), digitOf (to) };
    return links.find (std::string_view (pair, 2)) != std::string_view::npos;
}

bool Algorithm::isHeard (int index) const           { return heard.find (digitOf (index)) != std::string_view::npos; }
bool Algorithm::hasFeedback (int index) const       { return feedback.find (digitOf (index)) != std::string_view::npos; }
bool Algorithm::isUsed (int index) const            { return isHeard (index) || links.find (digitOf (index)) != std::string_view::npos; }

const Algorithm* findAlgorithm (std::string_view name)
{
    const auto isSame = [=] (const Algorithm& a)
    {
        return std::equal (a.name.begin(), a.name.end(), name.begin(), name.end(),
                           [] (char x, char y) { return std::tolower ((unsigned char) x) == std::tolower ((unsigned char) y); });
    };
    const auto found = std::find_if (std::begin (list), std::end (list), isSame);
    return found != std::end (list) ? found : nullptr;
}

std::vector<ParameterChange> changesFor (const Algorithm& algorithm, std::span<const float> now)
{
    std::vector<ParameterChange> changes;
    const auto want = [&] (int index, float value) { if (now[(std::size_t) index] != value) changes.push_back ({ index, value }); };
    const auto isOn = [&] (int i) { return now[(std::size_t) p::of (i, p::isOn)] > 0.5f; };

    for (int i = 0; i < numOperators; ++i)
    {
        want (p::of (i, p::isOn), algorithm.isUsed (i) ? 1.0f : 0.0f);
        if (! algorithm.isUsed (i)) continue;

        const int output = p::of (i, p::output);
        want (output, algorithm.isHeard (i) ? kept (isOn (i) ? now[(std::size_t) output] : 0.0f, 100) : 0.0f);

        for (int by = 0; by < numOperators; ++by)
        {
            const int index = p::modulation (i, by);
            const float amount = isOn (i) && isOn (by) ? now[(std::size_t) index] : 0.0f;
            const bool isWanted = by == i ? algorithm.hasFeedback (i) : algorithm.isLinked (i, by);
            want (index, isWanted ? kept (amount, by == i ? usualFeedback : usualAmount) : 0.0f);
        }
    }

    return changes;
}
}
