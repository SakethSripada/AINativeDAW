#include "BarMap.h"
#include <algorithm>
#include <charconv>

namespace daw::notation
{
namespace
{
Ticks roundDown (Ticks t, Ticks step)
{
    const auto rest = t % step;
    return t - (rest < 0 ? rest + step : rest);
}
}

Result<Meter> parseMeter (std::string_view text)
{
    Meter meter;
    const auto* end = text.data() + text.size();
    const auto top = std::from_chars (text.data(), end, meter.top);
    const bool hasSlash = top.ec == std::errc() && top.ptr != end && *top.ptr == '/';
    const auto bottom = hasSlash ? std::from_chars (top.ptr + 1, end, meter.bottom) : top;

    if (! hasSlash || bottom.ec != std::errc() || bottom.ptr != end || meter.top < 1 || meter.top > 32
        || ! (meter.bottom == 2 || meter.bottom == 4 || meter.bottom == 8 || meter.bottom == 16))
        return Error { "'" + std::string (text) + "' is not a time signature; write 4/4 or 6/8" };

    return meter;
}

BarMap::BarMap (std::vector<Change> changes)
{
    std::stable_sort (changes.begin(), changes.end(), [] (auto& a, auto& b) { return a.bar < b.bar; });
    list.push_back ({});

    for (auto& c : changes)
    {
        const auto& last = list.back();
        c.start = last.start + (c.bar - last.bar) * last.meter.bar();
        if (c.bar <= last.bar) list.back().meter = c.meter;
        else                   list.push_back (c);
    }
}

const BarMap::Change& BarMap::at (Ticks t) const
{
    const auto after = std::upper_bound (list.begin() + 1, list.end(), t, [] (Ticks time, auto& c) { return time < c.start; });
    return *(after - 1);
}

int BarMap::barAt (Ticks t) const
{
    const auto& c = at (t);
    return c.bar + (int) (roundDown (t - c.start, c.meter.bar()) / c.meter.bar());
}

Ticks BarMap::startOf (int bar) const
{
    const auto after = std::upper_bound (list.begin() + 1, list.end(), bar, [] (int number, auto& c) { return number < c.bar; });
    const auto& c = *(after - 1);
    return c.start + (bar - c.bar) * c.meter.bar();
}

Position BarMap::toPosition (Ticks t) const
{
    const int bar = barAt (t);
    return { bar, t - startOf (bar) + ticksPerBeat };
}

Ticks BarMap::snapDown (Ticks t, Ticks grid) const
{
    if (grid <= 0) return t;
    const auto& c = at (t);
    const auto usualBar = list.front().meter.bar();
    if (grid % usualBar == 0) return c.start + roundDown (t - c.start, grid / usualBar * c.meter.bar());

    const auto start = startOf (barAt (t));
    return start + roundDown (t - start, grid);
}

Ticks BarMap::next (Ticks line, Ticks grid) const
{
    if (grid <= 0) return line + 1;
    const auto& c = at (line);
    const auto usualBar = list.front().meter.bar();
    const bool isBars = grid % usualBar == 0;
    const auto step = isBars ? grid / usualBar * c.meter.bar() : grid;

    // A bar that isn't a whole number of steps, or a change of meter, cuts the last step short.
    const auto limit = isBars ? (&c == &list.back() ? line + step : (&c + 1)->start) : startOf (barAt (line) + 1);
    return std::min (line + step, limit);
}

Ticks BarMap::snapUp (Ticks t, Ticks grid) const
{
    const auto line = snapDown (t, grid);
    return line == t ? t : next (line, grid);
}

Ticks BarMap::snap (Ticks t, Ticks grid) const
{
    if (grid <= 0) return t;
    const auto before = snapDown (t, grid), after = next (before, grid);
    return after - t <= t - before ? after : before;
}
}
