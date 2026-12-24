#include "TimeMap.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
namespace
{
/** The line that goes for a place, by its first point. */
std::size_t lineAt (const std::vector<TimeMap::Point>& list, double place, double TimeMap::Point::* axis)
{
    const auto after = std::upper_bound (list.begin() + 1, list.end() - 1, place, [&] (double p, auto& point) { return p < point.*axis; });
    return (std::size_t) (after - list.begin()) - 1;
}

double along (const TimeMap::Point& a, const TimeMap::Point& b, double place, double TimeMap::Point::* from, double TimeMap::Point::* to)
{
    return a.*to + (place - a.*from) * (b.*to - a.*to) / (b.*from - a.*from);
}
}

TimeMap::TimeMap (std::vector<Point> points) : list (std::move (points))
{
    if (list.empty()) list.push_back ({});
    if (list.size() == 1) list.push_back ({ list[0].output + 1, list[0].input + 1 });
}

double TimeMap::inputAt (double output) const
{
    const auto i = lineAt (list, output, &Point::output);
    return along (list[i], list[i + 1], output, &Point::output, &Point::input);
}

double TimeMap::outputAt (double input) const
{
    const auto i = lineAt (list, input, &Point::input);
    return along (list[i], list[i + 1], input, &Point::input, &Point::output);
}

double TimeMap::speedAt (double output) const
{
    const auto i = lineAt (list, output, &Point::output);
    return (list[i + 1].input - list[i].input) / (list[i + 1].output - list[i].output);
}

TimeMap TimeMap::withInputDividedBy (double factor) const
{
    auto points = list;
    for (auto& p : points) p.input /= factor;
    return TimeMap { std::move (points) };
}

TimeMap TimeMap::between (double attack, double next, double kept) const
{
    // Half of the way at most, so that something is left to make up for it.
    const double start = std::round (outputAt (attack)), end = outputAt (next), after = std::min (kept, 0.5 * std::min (next - attack, end - start));
    std::vector<Point> points { { start - 1, attack - 1 }, { start + after, attack + after } };

    for (auto& p : list)
        if (p.output > points.back().output + 1 && p.input > points.back().input + 1 && p.output < end - 1 && p.input < next - 1) points.push_back (p);

    points.push_back ({ end, next });
    points.push_back ({ end + 1000, inputAt (end + 1000) });        // and on as before
    return TimeMap { std::move (points) };
}
}
