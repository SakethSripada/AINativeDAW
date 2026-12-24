#include "Rearrange.h"
#include "model/Clips.h"
#include "model/Sections.h"
#include "model/SongTime.h"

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
Status moveClips (Transaction& t, const std::vector<Placed>& pieces, const notation::BarMap& newBars)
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

        if (parts.front().to != clip.start) t.changed (ref, "start", notation::printPosition (project.toPosition (clip.start)), notation::printPosition (newBars.toPosition (parts.front().to)));
        if (parts.front().end - parts.front().from != clip.length) t.changed (ref, "len");
    }

    return Ok {};
}

//==============================================================================
std::vector<Stretch> stretchesOf (const std::vector<Placed>& pieces, const Curve& curve)
{
    std::vector<Stretch> result;
    for (auto& p : pieces) result.push_back ({ &curve, p.from, p.end, p.to });
    return result;
}

void moveAutomation (Transaction& t, const std::vector<Placed>& pieces)
{
    std::vector<te::AutomatableParameter*> parameters;
    t.project.edit().visitAllAutomatableParams (true, [&] (te::AutomatableParameter& p) { if (p.hasAutomationPoints()) parameters.push_back (&p); });

    for (auto* parameter : parameters)
        if (const auto curve = readCurve (t.project, *parameter); ! curve.isFlat()) writeCurve (t.project, *parameter, join (stretchesOf (pieces, curve)));
}

std::vector<songtime::TempoChange> moveTempos (const te::Edit& edit, const std::vector<Placed>& pieces)
{
    Curve curve { {}, [&] (Ticks at) { return songtime::tempoAt (edit, at); } };
    for (auto& c : songtime::temposOf (edit)) curve.points.push_back ({ c.at, c.bpm, c.glides ? 0.0f : 1.0f });
    const auto moved = join (stretchesOf (pieces, curve));
    std::vector<songtime::TempoChange> result;

    for (auto& p : moved)
    {
        // Where a glide is cut off, it still gets as far as it had come.
        if (! result.empty() && result.back().at == p.at)
        {
            if (result.size() > 1 && result[result.size() - 2].glides && result.back().bpm != p.value) result.back().at -= 1;
            else result.pop_back();
        }

        const bool glides = p.bend < 1.0f;
        if (result.empty() || result.back().bpm != p.value || result.back().glides || glides) result.push_back ({ p.at, p.value, glides });
    }

    return result;
}

notation::BarMap moveMeters (const notation::BarMap& bars, const std::vector<Placed>& pieces)
{
    if (bars.changes().size() == 1) return bars;
    std::vector<notation::BarMap::Change> result;
    Ticks lastStart = 0;

    const auto add = [&] (Ticks at, const notation::Meter& meter)
    {
        if (! result.empty() && result.back().meter == meter) return;

        // A cut in the middle of a bar leaves no line there; the nearest one has to do.
        const auto bar = result.empty() ? 1 : result.back().bar + (int) std::llround ((double) (at - lastStart) / (double) result.back().meter.bar());
        if (! result.empty() && bar == result.back().bar) { result.back().meter = meter; return; }
        lastStart = result.empty() ? 0 : lastStart + (bar - result.back().bar) * result.back().meter.bar();
        result.push_back ({ bar, meter });
    };

    for (auto& p : pieces)
    {
        add (p.to, bars.at (p.from).meter);
        for (auto& c : bars.changes())
            if (c.start > p.from && c.start < p.end) add (p.to + c.start - p.from, c.meter);
    }

    return notation::BarMap (std::move (result));
}

//==============================================================================
Status moveSections (Transaction& t, const std::vector<Placed>& pieces, const notation::BarMap& newBars)
{
    struct New { int from; std::string name, color; Ticks start; bool isCopy; };
    std::vector<New> wanted;
    const auto before = sections::all (t.project);

    for (auto& p : pieces)
        for (auto& s : before)
            if (s.start >= p.from && s.start < p.end)
                wanted.push_back ({ s.number, s.name, s.color, p.to + s.start - p.from, p.isCopy });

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
            if (old != w.start) t.changed ({ Kind::section, w.from }, "start", notation::printPosition (t.project.toPosition (old)), notation::printPosition (newBars.toPosition (w.start)));
        }
        else
        {
            const auto added = sections::add (t.project, w.name, w.start);
            if (! added) return added.error();
            if (! w.color.empty()) sections::setColor (t.project, added->number, w.color);
            t.added (*added);
        }
    }

    return Ok {};
}
}

Status rearrange (Transaction& t, const std::vector<Piece>& pieces)
{
    const auto placed = placeAll (pieces);
    const auto newBars = moveMeters (t.project.bars(), placed);
    if (auto status = moveClips (t, placed, newBars); ! status) return status;
    moveAutomation (t, placed);
    if (auto status = moveSections (t, placed, newBars); ! status) return status;

    // Last, because everything has just been put on the beats where it belongs.
    if (! songtime::hasOneTempo (t.project.edit()))
        if (auto status = songtime::setTempos (t.project, moveTempos (t.project.edit(), placed)); ! status) return status;
    if (newBars.changes() != t.project.bars().changes()) songtime::setMeters (t.project, newBars);
    return Ok {};
}
}
