#include "Time.h"
#include <array>
#include <charconv>
#include <cmath>

namespace daw::notation
{
namespace
{
constexpr int maxDigits = 9;        // keeps every product below inside 64 bits

/** Takes digits from the front of the text. */
std::optional<Ticks> takeInteger (std::string_view& text)
{
    Ticks value = 0;
    std::size_t n = 0;

    while (n < text.size() && text[n] >= '0' && text[n] <= '9')
        value = value * 10 + (text[n++] - '0');

    if (n == 0 || n > maxDigits)
        return {};

    text.remove_prefix (n);
    return value;
}

/** Takes a decimal number and returns it in ticks. */
std::optional<Ticks> takeDecimal (std::string_view& text)
{
    Ticks whole = 0, digits = 0, scale = 1;
    const bool hasWhole = ! text.empty() && text.front() != '.';

    if (hasWhole)
    {
        const auto value = takeInteger (text);
        if (! value) return {};
        whole = *value;
    }

    if (! text.empty() && text.front() == '.')
    {
        text.remove_prefix (1);
        const auto before = text.size();
        const auto value = takeInteger (text);
        if (! value) return {};
        digits = *value;

        for (auto n = before - text.size(); n > 0; --n)
            scale *= 10;
    }
    else if (! hasWhole)
    {
        return {};
    }

    return whole * ticksPerBeat + scaled (digits, ticksPerBeat, scale);
}

bool take (std::string_view& text, char c)
{
    if (text.empty() || text.front() != c)
        return false;

    text.remove_prefix (1);
    return true;
}

std::optional<Ticks> takeFraction (std::string_view& text)
{
    const auto top = takeInteger (text);
    if (! top || ! take (text, '/')) return {};
    const auto bottom = takeInteger (text);
    if (! bottom || *bottom == 0) return {};
    return scaled (*top, ticksPerBeat, *bottom);
}
}

Ticks fromBeats (double beats)
{
    return (Ticks) std::llround (beats * (double) ticksPerBeat);
}

std::optional<Ticks> parseTicks (std::string_view text)
{
    if (text.find_first_of ("+-") == std::string_view::npos && text.find ('/') != std::string_view::npos)
    {
        const auto value = takeFraction (text);
        return text.empty() ? value : std::nullopt;
    }

    const auto base = takeDecimal (text);
    if (! base) return {};
    if (text.empty()) return base;

    const int sign = text.front() == '+' ? 1 : text.front() == '-' ? -1 : 0;
    if (sign == 0) return {};
    text.remove_prefix (1);

    std::optional<Ticks> offset;

    if (text.back() == 't')
    {
        offset = takeInteger (text);
        take (text, 't');
    }
    else
    {
        offset = takeFraction (text);
    }

    if (! offset || ! text.empty()) return {};
    return *base + sign * *offset;
}

std::string printTicks (Ticks t)
{
    if (t < 0)
        return "0-" + std::to_string (-t) + "t";

    const Ticks beat = t / ticksPerBeat, rest = t % ticksPerBeat;

    if (rest == 0)
        return std::to_string (beat);

    if (rest * 1000 % ticksPerBeat == 0)
    {
        auto digits = std::to_string (1000 + rest * 1000 / ticksPerBeat).substr (1);
        digits.erase (digits.find_last_not_of ('0') + 1);
        return (beat > 0 ? std::to_string (beat) : std::string()) + "." + digits;
    }

    for (const Ticks bottom : { 3, 5, 6, 7, 9, 12, 24, 48 })
    {
        const auto top = scaled (rest, bottom, ticksPerBeat);

        if (top > 0 && scaled (top, ticksPerBeat, bottom) == rest)
            return (beat > 0 ? std::to_string (beat) + "+" : std::string()) + std::to_string (top) + "/" + std::to_string (bottom);
    }

    return rest <= ticksPerBeat / 2 ? std::to_string (beat) + "+" + std::to_string (rest) + "t"
                                    : std::to_string (beat + 1) + "-" + std::to_string (ticksPerBeat - rest) + "t";
}

Result<Position> parsePosition (std::string_view text)
{
    const auto fail = [&] { return Error { "'" + std::string (text) + "' is not a position; write bar or bar.beat from 1, e.g. 5, 5.3 or 5.3.5" }; };
    auto rest = text;
    const auto bar = takeInteger (rest);

    if (! bar || *bar < 1)
        return fail();

    Position position { (int) *bar, ticksPerBeat };

    if (rest.empty())
        return position;

    if (! take (rest, '.'))
        return fail();

    const auto beat = parseTicks (rest);

    if (! beat || *beat < ticksPerBeat)
        return fail();

    position.beat = *beat;
    return position;
}

std::string printPosition (const Position& p)
{
    return std::to_string (p.bar) + (p.beat == ticksPerBeat ? std::string() : "." + printTicks (p.beat));
}
}
