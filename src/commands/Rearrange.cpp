#include "Rearrange.h"
#include "model/Clips.h"
#include "model/Sections.h"

namespace daw::commands
{
namespace
{
/** A stretch of the old song and where it goes. */
struct Placed { Ticks from, end, to; bool isCopy; };

std::vector<Placed> placeAll (const std::vector<Piece>& pieces)
{
    std::vector<Placed> result;
    Ticks to = 0;

    for (auto& p : pieces)
    {
        // Pieces that stay together count as one, so nothing is cut between them.
        if (! result.empty() && result.back().end == p.from && result.back().to + (result.back().end - result.back().from) == to && result.back().isCopy == p.isCopy)
            result.back().end = p.end;
        else if (p.end > p.from)
            result.push_back ({ p.from, p.end, to, p.isCopy });

        to += p.end - p.from + p.silence;
    }

    return result;
}

//==============================================================================
Status moveClips (Transaction& t, const std::vector<Placed>& pieces)
{
    auto& project = t.project;

    for (auto& clip : clips::all (project))
    {
        std::vector<Placed> parts;

        for (auto& p : pieces)
            if (const auto from = std::max (clip.start, p.from), end = std::min (clip.end(), p.end); from < end)
                parts.push_back ({ from, end, p.to + from - p.from, p.isCopy });

        const Ref ref { Kind::clip, clip.number };

        if (parts.empty())
        {
            t.removed (ref);
            clips::remove (project, clip);
            continue;
        }

        const auto put = [&] (int number, const Placed& part)
        {
            if (part.from != clip.start || part.end != clip.end()) clips::trim (project, clips::find (project, number), part.from, part.end);
            if (part.to != part.from) clips::move (project, clips::find (project, number), part.to);
        };

        std::stable_partition (parts.begin(), parts.end(), [] (auto& p) { return ! p.isCopy; });     // the first keeps the number

        for (std::size_t i = 1; i < parts.size(); ++i)
        {
            const auto copy = clips::copy (project, clip, clip.start);
            if (! copy) return Error { ref.toString() + " can't be copied" };
            put (copy->number, parts[i]);
            t.added (*copy);
        }

        put (clip.number, parts.front());

        if (parts.front().to != clip.start) t.changed (ref, "start", notation::printPosition (project.toPosition (clip.start)), notation::printPosition (project.toPosition (parts.front().to)));
        if (parts.front().end - parts.front().from != clip.length) t.changed (ref, "len");
    }

    return Ok {};
}

//==============================================================================
struct Point { Ticks at; float value, curve; bool isJoint = false; };

/** A curve on the new timeline. At a joint it jumps from the value that the part before had
    reached to the value that the next one starts with. */
std::vector<Point> moveCurve (const std::vector<Point>& points, const std::vector<Placed>& pieces, const std::function<float (Ticks)>& valueAt)
{
    std::vector<Point> result;

    const auto isPointAt = [&] (Ticks at) { return std::any_of (points.begin(), points.end(), [at] (auto& p) { return p.at == at; }); };

    /** The bend of the way that crosses this place, or 0 outside the points. */
    const auto curveThrough = [&] (Ticks at)
    {
        float curve = 0;
        for (auto& p : points) if (p.at <= at) curve = p.curve;
        return at >= points.back().at ? 0.0f : curve;
    };

    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        const auto& p = pieces[i];
        const auto shift = p.to - p.from;
        const bool isFirst = i == 0 && p.from == 0;

        if (! isFirst && ! isPointAt (p.from))
            result.push_back ({ p.to, valueAt (p.from), curveThrough (p.from), true });

        for (auto& point : points)
            if (point.at >= p.from && point.at < p.end)
                result.push_back ({ point.at + shift, point.value, point.curve });

        if (p.end >= restOfSong) continue;

        // Just before the end, in case the curve jumps there.
        const auto value = isPointAt (p.end) ? std::find_if (points.begin(), points.end(), [&] (auto& point) { return point.at == p.end; })->value : valueAt (p.end);
        const bool holds = ! result.empty() && result.back().curve >= 1.0f;
        result.push_back ({ p.end + shift, holds ? result.back().value : value, 1.0f, true });
    }

    // Joints within a flat stretch do nothing.
    for (auto i = (std::ptrdiff_t) result.size(); --i > 0;)
    {
        const auto& point = result[(std::size_t) i];
        const bool isLast = i + 1 == (std::ptrdiff_t) result.size();
        if (point.isJoint && result[(std::size_t) i - 1].value == point.value && (isLast || result[(std::size_t) i + 1].value == point.value))
            result.erase (result.begin() + i);
    }

    return result;
}

void moveAutomation (Transaction& t, const std::vector<Placed>& pieces)
{
    auto& edit = t.project.edit();
    auto& tempo = edit.tempoSequence;
    const auto timeOf = [&] (Ticks ticks) { return tempo.toTime (te::BeatPosition::fromBeats (notation::toBeats (ticks))); };

    std::vector<te::AutomatableParameter*> parameters;
    edit.visitAllAutomatableParams (true, [&] (te::AutomatableParameter& p) { if (p.hasAutomationPoints()) parameters.push_back (&p); });

    for (auto* parameter : parameters)
    {
        auto& curve = parameter->getCurve();
        std::vector<Point> points;

        for (int i = 0; i < curve.getNumPoints(); ++i)
            points.push_back ({ notation::fromBeats (tempo.toBeats (curve.getPointTime (i)).inBeats()), curve.getPointValue (i), curve.getPointCurve (i) });

        // A constant value is the same in every order.
        if (std::all_of (points.begin(), points.end(), [&] (auto& p) { return p.value == points.front().value; })) continue;

        const auto moved = moveCurve (points, pieces, [&] (Ticks at) { return te::getValueAt (*parameter, timeOf (at)); });
        for (int i = curve.getNumPoints(); --i >= 0;) curve.removePoint (i, &t.project.undo());
        for (auto& p : moved) curve.addPoint (timeOf (p.at), p.value, p.curve, &t.project.undo());
    }
}

//==============================================================================
Status moveSections (Transaction& t, const std::vector<Placed>& pieces)
{
    struct New { int from; std::string name; Ticks start; bool isCopy; };
    std::vector<New> wanted;
    const auto before = sections::all (t.project);

    for (auto& p : pieces)
        for (auto& s : before)
            if (s.start >= p.from && s.start < p.end)
                wanted.push_back ({ s.number, s.name, p.to + s.start - p.from, p.isCopy });

    for (auto& s : before)
        if (std::none_of (wanted.begin(), wanted.end(), [&] (auto& w) { return w.from == s.number && ! w.isCopy; }))
        {
            t.removed ({ Kind::section, s.number });
            sections::remove (t.project, s.number);
        }

    // Far away first, because no two may start at the same place on the way.
    for (auto& s : before)
        if (sections::find (t.project, s.number))
            if (auto status = sections::setStart (t.project, s.number, s.start + restOfSong); ! status) return status;

    for (auto& w : wanted)
    {
        if (! w.isCopy)
        {
            if (auto status = sections::setStart (t.project, w.from, w.start); ! status) return status;
            const auto old = std::find_if (before.begin(), before.end(), [&] (auto& s) { return s.number == w.from; })->start;
            if (old != w.start) t.changed ({ Kind::section, w.from }, "start", notation::printPosition (t.project.toPosition (old)), notation::printPosition (t.project.toPosition (w.start)));
        }
        else
        {
            const auto added = sections::add (t.project, w.name, w.start);
            if (! added) return added.error();
            t.added (*added);
        }
    }

    return Ok {};
}
}

Status rearrange (Transaction& t, const std::vector<Piece>& pieces)
{
    const auto placed = placeAll (pieces);
    if (auto status = moveClips (t, placed); ! status) return status;
    moveAutomation (t, placed);
    return moveSections (t, placed);
}
}
