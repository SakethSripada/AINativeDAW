#include "ArpPattern.h"
#include <charconv>

namespace daw::dsp::arp
{
namespace
{
/** Takes a number from the front of the text. */
bool take (std::string_view& text, int low, int high, int& value)
{
    const auto [end, error] = std::from_chars (text.data(), text.data() + text.size(), value);
    if (error != std::errc() || value < low || value > high) return false;
    text.remove_prefix ((std::size_t) (end - text.data()));
    return true;
}

/** Empty if the step is right. */
std::string parseStep (std::string_view word, Step& step)
{
    const auto wrong = [&] (std::string_view why) { return "'" + std::string (word) + "' " + std::string (why); };
    auto rest = word.substr (1);

    switch (word.front())
    {
        case 'x': step.kind = Step::Kind::next; break;
        case 'c': step.kind = Step::Kind::chord; break;
        case '_': step.kind = Step::Kind::tie; break;
        case '-': step.kind = Step::Kind::rest; break;
        default:
            step.kind = Step::Kind::key;
            rest = word;
            if (! take (rest, 1, 16, step.key)) return wrong ("is not a step; those are x next note, c chord, 1 to 16 one key, _ hold and - rest");
            --step.key;
    }

    while (! rest.empty())
    {
        const char mark = rest.front();
        rest.remove_prefix (1);
        int number = 0;

        if (mark == '^' && step.octave < 3) ++step.octave;
        else if (mark == 'v' && step.octave > -3) --step.octave;
        else if (mark == '!' && take (rest, 1, 200, number)) step.velocity = (float) number * 0.01f;
        else if (mark == '*' && take (rest, 1, 8, number)) step.times = number;
        else if (mark == '?' && take (rest, 1, 100, number)) step.chance = (float) number * 0.01f;
        else return wrong ("can only end in ^ or v up to three octaves, !1 to !200, *1 to *8 and ?1 to ?100");
    }

    if ((step.kind == Step::Kind::tie || step.kind == Step::Kind::rest) && ! (step == Step { .kind = step.kind })) return wrong ("is silent, so nothing can follow it");
    return {};
}
}

int Pattern::tiesAfter (int step) const
{
    int ties = 0;
    while (ties < size - 1 && steps[(std::size_t) ((step + ties + 1) % size)].kind == Step::Kind::tie) ++ties;
    return ties;
}

DataResult parsePattern (std::string_view text)
{
    auto pattern = std::make_shared<Pattern>();
    int count = 0;

    while (true)
    {
        const auto start = text.find_first_not_of (" |\t\n");
        if (start == std::string_view::npos) break;
        text.remove_prefix (start);
        const auto word = text.substr (0, text.find_first_of (" |\t\n"));
        text.remove_prefix (word.size());
        if (count == Pattern::maxSteps) return { nullptr, "a pattern has up to 32 steps" };
        if (auto error = parseStep (word, pattern->steps[(std::size_t) count++]); ! error.empty()) return { nullptr, std::move (error) };
    }

    pattern->size = std::max (1, count);
    pattern->numNext = 0;
    for (int i = 0; i < pattern->size; ++i)
    {
        pattern->nextBefore[(std::size_t) i] = pattern->numNext;
        if (pattern->steps[(std::size_t) i].kind == Step::Kind::next) ++pattern->numNext;
    }

    return { std::move (pattern), {} };
}

std::string printPattern (std::span<const Step> steps)
{
    std::string text;

    for (auto& s : steps)
    {
        if (! text.empty()) text += ' ';

        switch (s.kind)
        {
            case Step::Kind::next:  text += 'x'; break;
            case Step::Kind::chord: text += 'c'; break;
            case Step::Kind::key:   text += std::to_string (s.key + 1); break;
            case Step::Kind::tie:   text += '_'; continue;
            case Step::Kind::rest:  text += '-'; continue;
        }

        text.append ((std::size_t) std::abs (s.octave), s.octave > 0 ? '^' : 'v');
        if (const int v = (int) (s.velocity * 100.0f + 0.5f); v != 100) text += "!" + std::to_string (v);
        if (s.times != 1) text += "*" + std::to_string (s.times);
        if (const int c = (int) (s.chance * 100.0f + 0.5f); c != 100) text += "?" + std::to_string (c);
    }

    return text;
}
}
