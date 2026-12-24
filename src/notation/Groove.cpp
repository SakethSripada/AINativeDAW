#include "Groove.h"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace daw::notation
{
namespace
{
constexpr int maxSteps = 128;

std::optional<int> wholeNumber (std::string_view text, int low, int high)
{
    if (text.starts_with ('+')) text.remove_prefix (1);
    int value = 0;
    const auto [end, error] = std::from_chars (text.data(), text.data() + text.size(), value);
    if (error != std::errc() || end != text.data() + text.size() || value < low || value > high) return {};
    return value;
}
}

bool Groove::isStraight() const
{
    return std::all_of (steps.begin(), steps.end(), [] (auto& s) { return s == Step(); });
}

const Groove::Step& Groove::stepAt (Ticks index) const
{
    return steps[(std::size_t) (restart > 0 ? index % restart : index) % steps.size()];
}

double Groove::played (Ticks at) const
{
    if (steps.empty()) return (double) at;
    const auto step = at / length;
    const double along = (double) (at % length) / (double) length;
    const auto lateAt = [&] (Ticks i) { return stepAt (i).late; };
    return ((double) step + lateAt (step) + along * (1.0 + lateAt (step + 1) - lateAt (step))) * (double) length;
}

Ticks Groove::written (double time) const
{
    if (isStraight()) return std::llround (time);

    // Notes keep their order when they are moved, and none moves by more than a step.
    Ticks low = std::llround (time) - length, high = low + 2 * length;

    while (high - low > 1)
    {
        const Ticks middle = low + (high - low) / 2;
        (played (middle) <= time ? low : high) = middle;
    }

    return time - played (low) <= played (high) - time ? low : high;
}

int Groove::velocity (Ticks at, int written) const
{
    if (steps.empty()) return written;
    return std::clamp ((int) std::lround (written * stepAt ((at + length / 2) / length).loudness * 0.01), 1, 127);
}

Groove Groove::inBars (Ticks bar) const
{
    auto result = *this;
    const auto stepsInBar = (int) (bar / length);

    // One of several bars keeps as many as are whole.
    if (stepsInBar > 0 && bar % length == 0) result.restart = std::max (1, (int) steps.size() / stepsInBar) * stepsInBar;
    return result;
}

Groove Groove::scaled (double amount) const
{
    auto result = *this;

    for (auto& s : result.steps)
    {
        s.late = std::clamp (s.late * amount, -0.5, 0.5);
        s.loudness = std::clamp ((int) std::lround (100.0 + (s.loudness - 100) * amount), 1, 200);
    }

    return result;
}

Groove swing (double amount, Ticks step)
{
    return { step, { {}, { std::clamp (amount, 0.0, 1.0) * 0.5 } } };
}

Groove takeGroove (const std::vector<Note>& notes, Ticks ticksPerBar)
{
    struct Sum { double late = 0, loudness = 0; int count = 0; };

    Groove groove;
    const auto numSteps = std::clamp<Ticks> (ticksPerBar / groove.length, 1, maxSteps);
    std::vector<Sum> sums ((std::size_t) numSteps);
    double loudness = 0;
    int count = 0;

    for (auto& n : notes)
    {
        if (n.mute || n.slide) continue;
        const auto nearest = (n.start + groove.length / 2) / groove.length;
        auto& sum = sums[(std::size_t) (nearest % numSteps)];
        sum.late += (double) (n.start - nearest * groove.length) / (double) groove.length;
        sum.loudness += n.velocity;
        ++sum.count;
        loudness += n.velocity;
        ++count;
    }

    // Whole percents, which is what the text form can say.
    for (auto& sum : sums)
        groove.steps.push_back (sum.count == 0 ? Groove::Step() : Groove::Step { std::round (100.0 * sum.late / sum.count) * 0.01,
                                                                                 std::clamp ((int) std::lround (100.0 * sum.loudness / sum.count * count / loudness), 1, 200) });
    return groove;
}

Result<Groove> parseGroove (std::string_view text)
{
    Groove groove;

    while (true)
    {
        const auto start = text.find_first_not_of (' ');
        if (start == std::string_view::npos) return groove;
        text.remove_prefix (start);
        const auto word = text.substr (0, text.find (' '));
        text.remove_prefix (word.size());

        const auto slash = word.find ('/');
        const auto late = wholeNumber (word.substr (0, slash), -50, 50);
        const auto loudness = slash == std::string_view::npos ? std::optional (100) : wholeNumber (word.substr (slash + 1), 1, 200);
        if (! late || ! loudness)
            return Error { "'" + std::string (word) + "' is not a groove step; write how late each sixteenth is, -50..50 % of a step, and its loudness after a slash: 0 12/80" };
        if (groove.steps.size() == maxSteps) return Error { "a groove has up to 128 steps" };
        groove.steps.push_back ({ *late * 0.01, *loudness });
    }
}

std::string printGroove (const Groove& groove)
{
    std::string text;

    for (auto& s : groove.steps)
    {
        text += (text.empty() ? "" : " ") + std::to_string (std::lround (s.late * 100.0));
        if (s.loudness != 100) text += "/" + std::to_string (s.loudness);
    }

    return text;
}
}
