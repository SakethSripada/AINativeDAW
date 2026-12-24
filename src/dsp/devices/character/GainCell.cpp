#include "GainCell.h"
#include <array>

namespace daw::dsp
{
namespace
{
struct Range { double attackFrom, attackTo, releaseFrom, releaseTo, kneeDb; };

constexpr std::array<Range, CharacterParameters::numModels> ranges
{{
    { 0.005, 0.03, 0.04, 0.2, 20 },
    { 0.00002, 0.0008, 0.05, 1.1, 5 },
    { 0.001, 0.025, 0.15, 3.0, 32 },
    { 0.0001, 0.03, 0.05, 1.2, 6 }
}};

double between (double from, double to, double place)   { return from * std::pow (to / from, place); }
}

double GainCell::attackSeconds (const Settings& s)      { const auto& r = ranges[s.model]; return between (r.attackFrom, r.attackTo, s.attack) * 4 / s.ratio; }
double GainCell::releaseSeconds (const Settings& s)     { const auto& r = ranges[s.model]; return between (r.releaseFrom, r.releaseTo, s.release); }

GainCell::Curve GainCell::curveFor (const Settings& s)
{
    // For the level at the output, which is already turned down. In the end that gives the ratio.
    return { s.ratio - 1, ranges[s.model].kneeDb };
}

double GainCell::wantedFor (double over) const
{
    // The knee lies around the threshold, and at the output it is as much narrower as the sound is turned down.
    const double width = curve.kneeDb * 0.5, x = over + width * 0.5;
    return x <= 0 ? 0 : x < width ? curve.slope * x * x / (2 * width) : curve.slope * (x - 0.5 * width);
}

/** Where the loop comes to rest: the reduction that is wanted for the level it leaves. */
double GainCell::settledFor (double over, const Curve& c)
{
    const double width = c.kneeDb * 0.5, a = over + width * 0.5, s = c.slope;
    if (a <= 0) return 0;
    const double onLine = s * (a - 0.5 * width) / (1 + s);
    return a - onLine >= width ? onLine : (s * a + width - std::sqrt (width * width + 2 * s * a * width)) / s;
}

double GainCell::reductionFor (double levelDb, const Settings& s)       { return settledFor (levelDb - s.thresholdDb, curveFor (s)); }

void GainCell::settle (double over)
{
    curve = goal;
    fast = reduction = settledFor (over, curve);
    slow = reduction * slowShare;
}

void GainCell::set (const Settings& s)
{
    settings = s;
    goal = curveFor (s);
    glide = onePoleCoefficient (0.01, rate);
    const bool isOptical = s.model == CharacterParameters::optical;

    // Listening to its own output makes the loop faster by the ratio.
    attackCoefficient = onePoleCoefficient (attackSeconds (s) * s.ratio, rate);
    releaseCoefficient = onePoleCoefficient (releaseSeconds (s), rate);
    slowShare = isOptical ? 0.55 : s.isReleaseAutomatic ? 0.6 : 0;
    slowUp = onePoleCoefficient (isOptical ? 0.25 : 0.15, rate);
    slowDown = onePoleCoefficient (isOptical ? 1.6 : 0.9, rate);
}

double GainCell::next (double over)
{
    curve.slope += (goal.slope - curve.slope) * glide;
    curve.kneeDb += (goal.kneeDb - curve.kneeDb) * glide;
    const double now = wantedFor (over - reduction);

    if (now > fast)
    {
        // The wanted reduction falls as the reduction grows. Taking that slope into account keeps the step from going too far.
        const double steeper = (now - wantedFor (over - reduction - 0.01)) * 100;
        fast += attackCoefficient * (now - fast) / (1 + attackCoefficient * steeper);
    }
    else fast += releaseCoefficient * (now - fast);

    if (slowShare > 0)
    {
        // What was turned down for long is let go slowly.
        const double held = reduction * slowShare;
        slow += (held > slow ? slowUp : slowDown) * (held - slow);
        reduction = std::max (fast, slow);
    }
    else
    {
        // Whatever was still held goes on from here at the usual pace.
        reduction = fast = std::max (fast, slow);
        slow = 0;
    }

    return reduction;
}
}
