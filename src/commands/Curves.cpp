#include "Curves.h"
#include <algorithm>

namespace daw::commands
{
bool Curve::isFlat() const
{
    return std::all_of (points.begin(), points.end(), [&] (auto& p) { return p.value == points.front().value; });
}

std::vector<Curve::Point> join (const std::vector<Stretch>& stretches)
{
    std::vector<Curve::Point> result;

    for (auto& s : stretches)
    {
        const auto& points = s.curve->points;
        const auto pointAt = [&] (Ticks at) { return std::find_if (points.begin(), points.end(), [at] (auto& p) { return p.at == at; }); };

        /** The bend of the way that crosses this place, or 0 outside the points. */
        const auto bendThrough = [&] (Ticks at)
        {
            float bend = 0;
            for (auto& p : points) if (p.at <= at) bend = p.bend;
            return points.empty() || at >= points.back().at ? 0.0f : bend;
        };

        const bool isBeginning = s.to == 0 && s.from == 0;
        if (s.isHeld || (! isBeginning && pointAt (s.from) == points.end()))
            result.push_back ({ s.to, s.curve->valueAt (s.from), s.isHeld ? 1.0f : bendThrough (s.from), true });

        if (! s.isHeld)
            for (auto& p : points)
                if (p.at >= s.from && p.at < s.end)
                    result.push_back ({ p.at + s.to - s.from, p.value, p.bend });

        if (s.end >= restOfSong) continue;

        // Just before the end, in case the curve jumps there.
        const auto last = pointAt (s.end);
        const double value = last != points.end() ? last->value : s.curve->valueAt (s.end);
        const bool holds = ! result.empty() && result.back().bend >= 1.0f;
        result.push_back ({ s.end + s.to - s.from, holds ? result.back().value : value, 1.0f, true });
    }

    // Joints within a flat stretch do nothing, nor do those where a value is held anyway or that the next point repeats.
    for (auto i = result.size(); i-- > 0;)
    {
        const auto& point = result[i];
        const auto* before = i > 0 ? &result[i - 1] : nullptr;
        const auto* after = i + 1 < result.size() ? &result[i + 1] : nullptr;
        const bool goesOn = before != nullptr && before->value == point.value && (after == nullptr || after->value == point.value || (before->bend >= 1.0f && point.bend >= 1.0f));
        const bool isRepeated = after != nullptr && after->at == point.at && after->value == point.value;
        if (point.isJoint && (goesOn || isRepeated)) result.erase (result.begin() + (std::ptrdiff_t) i);
    }

    return result;
}

Curve readCurve (const Project& p, te::AutomatableParameter& parameter)
{
    const auto& tempo = p.edit().tempoSequence;
    const auto& engineCurve = parameter.getCurve();
    Curve curve { {}, [&] (Ticks at) { return (double) te::getValueAt (parameter, tempo.toTime (te::BeatPosition::fromBeats (notation::toBeats (at)))); } };

    for (int i = 0; i < engineCurve.getNumPoints(); ++i)
        curve.points.push_back ({ notation::fromBeats (tempo.toBeats (engineCurve.getPointTime (i)).inBeats()), engineCurve.getPointValue (i), engineCurve.getPointCurve (i) });

    return curve;
}

void writeCurve (const Project& p, te::AutomatableParameter& parameter, const std::vector<Curve::Point>& points)
{
    auto& curve = parameter.getCurve();
    for (int i = curve.getNumPoints(); --i >= 0;) curve.removePoint (i, &p.undo());
    for (auto& point : points) curve.addPoint (p.edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (point.at))), (float) point.value, point.bend, &p.undo());
}
}
