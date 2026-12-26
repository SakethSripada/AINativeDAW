#include "AutomationWriter.h"
#include "commands/Properties.h"
#include "ui/support/Workspace.h"
#include <algorithm>

namespace daw::ui
{
namespace
{
constexpr float closeEnough = 0.004f;       // of the whole range, which nobody hears or sees

te::AutomatableParameter* parameterFor (const Project& p, Ref ref, const std::string& name)
{
    const auto property = commands::findProperty (p, ref, name);
    return property ? commands::parameterOf (p, ref, *property) : nullptr;
}

/** Marks which points of a stretch are needed, from the farthest one on. */
void keepNeeded (const std::vector<AutomationPoint>& points, std::size_t first, std::size_t last, float tolerance, std::vector<bool>& isKept)
{
    if (last <= first + 1) return;
    std::size_t farthest = first;
    float most = tolerance;

    for (std::size_t i = first + 1; i < last; ++i)
    {
        const double way = points[last].at > points[first].at ? (double) (points[i].at - points[first].at) / (double) (points[last].at - points[first].at) : 0.0;
        if (const float off = std::abs (points[i].level - points[first].level - (float) way * (points[last].level - points[first].level)); off > most)
        {
            most = off;
            farthest = i;
        }
    }

    if (farthest == first) return;
    isKept[farthest] = true;
    keepNeeded (points, first, farthest, tolerance, isKept);
    keepNeeded (points, farthest, last, tolerance, isKept);
}
}

std::vector<AutomationPoint> simplified (const std::vector<AutomationPoint>& points, float tolerance)
{
    if (points.size() < 3) return points;
    std::vector<bool> isKept (points.size());
    isKept.front() = isKept.back() = true;
    keepNeeded (points, 0, points.size() - 1, tolerance, isKept);
    std::vector<AutomationPoint> kept;
    for (std::size_t i = 0; i < points.size(); ++i) if (isKept[i]) kept.push_back (points[i]);
    return kept;
}

AutomationWriter::Playhead AutomationWriter::Playhead::of (const Transport& t)
{
    return { [&t] { return t.position(); }, [&t] { return t.isPlaying() ? t.playingLoop() : std::nullopt; } };
}

AutomationWriter::AutomationWriter (const Project& p, Playhead h) : project (p), playhead (std::move (h)) {}

bool AutomationWriter::canWrite (const Project& p, const std::vector<commands::Session::PropertyValue>& values)
{
    return ! values.empty() && std::all_of (values.begin(), values.end(), [&] (auto& v) { return parameterFor (p, v.object, v.property) != nullptr; });
}

void AutomationWriter::cameFrom (AutomationKey key, float level)     { origins.emplace_back (std::move (key), level); }

void AutomationWriter::write (const std::vector<commands::Session::PropertyValue>& values)
{
    const auto now = playhead.position();

    for (auto& v : values)
    {
        const AutomationKey key { v.object, v.property };
        const auto value = AutomatedValue::find (project, key);
        const auto level = value ? value->levelFor (toJuce (v.value)) : Result<float> (Error { "can't be automated" });
        if (! level) continue;
        auto found = std::find_if (list.begin(), list.end(), [&] (auto& w) { return w.key == key; });

        if (found == list.end())
        {
            auto* parameter = parameterFor (project, key.ref, key.property);
            auto before = commands::automationPoints (project, *parameter);
            const auto origin = std::find_if (origins.begin(), origins.end(), [&] (auto& o) { return o.first == key; });
            if (before.empty()) before.push_back ({ 0, origin != origins.end() ? origin->second : parameter->valueRange.convertTo0to1 (parameter->getCurrentExplicitValue()), 0.0f });
            list.push_back ({ key, std::move (before), now, { { now, *level, 0.0f } } });
            continue;
        }

        goTo (*found, now);
        auto& drawn = found->drawn;
        if (drawn.back().at == now) drawn.back().level = *level; else drawn.push_back ({ now, *level, 0.0f });
    }
}

/** Holds the last value up to here. If the song went around meanwhile, that is to the end of the loop and
    on from its start. */
void AutomationWriter::goTo (Written& w, Ticks now) const
{
    auto last = w.drawn.back();

    if (now < last.at)
    {
        const auto loop = playhead.loop();
        if (! loop) return;
        w.drawn.push_back ({ std::max (last.at, loop->end), last.level, 0.0f });
        w.before = curveOf (w, true);
        w.start = std::min (loop->start, now);
        last.at = w.start;
        w.drawn = { last };
    }

    if (now > last.at) w.drawn.push_back ({ now, last.level, 0.0f });
}

std::vector<AutomationKey> AutomationWriter::keys() const
{
    std::vector<AutomationKey> all;
    for (auto& w : list) all.push_back (w.key);
    return all;
}

void AutomationWriter::finish()     { for (auto& w : list) goTo (w, playhead.position()); }

std::vector<AutomationPoint> AutomationWriter::curveOf (const Written& w, bool isFinished)
{
    std::vector<AutomationPoint> points;
    for (auto& p : w.before) if (p.at < w.start) points.push_back (p);

    // It jumps to where the control was taken.
    const float reached = levelAt (w.before, w.start);
    if (! points.empty() && reached != w.drawn.front().level) points.push_back ({ w.start, reached, notation::hold });
    const auto drawn = simplified (w.drawn, closeEnough);
    points.insert (points.end(), drawn.begin(), drawn.end());
    if (! isFinished) return points;

    const Ticks end = w.drawn.back().at;
    points.back().bend = notation::hold;
    float bend = 0.0f;
    for (auto& p : w.before) if (p.at <= end) bend = p.bend;
    points.push_back ({ end, levelAt (w.before, end), end < w.before.back().at ? bend : 0.0f });
    for (auto& p : w.before) if (p.at > end) points.push_back (p);
    return points;
}

Status AutomationWriter::draw (commands::Transaction& t, bool isFinished) const
{
    for (auto& w : list)
        if (const auto done = commands::AutomationDraw::run (t, { { w.key.ref, w.key.property }, curveOf (w, isFinished) }); ! done) return done.error();

    return Ok {};
}
}
