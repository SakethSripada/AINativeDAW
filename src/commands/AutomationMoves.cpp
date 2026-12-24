#include "commands/AutomationCommands.h"
#include "commands/ClipEdits.h"
#include "commands/Curves.h"
#include "commands/Properties.h"
#include <algorithm>
#include <map>

/** Automation that goes elsewhere: along with clips, or to other bars and values. */
namespace daw::commands
{
namespace
{
struct Part { Ticks start = 0, end = 0; };

/** The parts in order, with those that touch as one, so that nothing is cut between them. */
std::vector<Part> joined (std::vector<Part> parts)
{
    std::sort (parts.begin(), parts.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    std::vector<Part> result;

    for (auto& p : parts)
        if (! result.empty() && p.start - result.back().end < clips::touching) result.back().end = std::max (result.back().end, p.end);
        else result.push_back (p);

    return result;
}

/** The curve after the parts have gone, or were copied, to their new places. What lands last is on top. */
std::vector<Stretch> shifted (const Curve& curve, const std::vector<Part>& parts, const Shift& shift)
{
    struct Landing { Part part; Ticks distance = 0; };
    std::vector<Landing> landings;
    std::vector<Ticks> borders { 0, restOfSong };

    for (int i = 0; i < shift.times; ++i)
        for (auto& p : parts)
        {
            const Ticks distance = shift.distance + i * shift.every;
            landings.push_back ({ { p.start + distance, p.end + distance }, distance });
            borders.insert (borders.end(), { p.start, p.end, p.start + distance, p.end + distance });
        }

    std::sort (borders.begin(), borders.end());
    borders.erase (std::unique (borders.begin(), borders.end()), borders.end());
    std::vector<Stretch> result;

    for (std::size_t i = 0; i + 1 < borders.size(); ++i)
    {
        const Ticks start = borders[i], end = borders[i + 1];
        const auto covers = [=] (const Part& p) { return p.start <= start && end <= p.end; };
        const auto landing = std::find_if (landings.rbegin(), landings.rend(), [&] (auto& l) { return covers (l.part); });
        Stretch next { &curve, start, end, start };

        if (landing != landings.rend())     { next.from -= landing->distance; next.end -= landing->distance; }
        else if (! shift.isCopy)            next.isHeld = std::any_of (parts.begin(), parts.end(), covers);

        if (! result.empty())
            if (auto& last = result.back(); last.isHeld == next.isHeld && last.end == next.from && last.to + last.end - last.from == next.to)
            {
                last.end = next.end;
                continue;
            }

        result.push_back (next);
    }

    return result;
}

/** Everything on a channel that has properties: itself, its devices, sends and modulators. */
std::vector<Ref> partsOf (const Project& p, Ref channel)
{
    std::vector<Ref> refs { channel };
    for (auto* device : p.devicesOn (channel))  refs.push_back ({ Kind::device, Project::numberOf (device->state) });
    for (auto* send : p.sendsOn (channel))      refs.push_back ({ Kind::device, Project::numberOf (send->state) });
    for (auto* m : p.modulatorsOn (channel))    refs.push_back ({ Kind::modulator, Project::numberOf (m->state) });
    return refs;
}

bool isIn (const te::Track& track, const te::Track& group)
{
    for (const auto* t = &track; t != nullptr; t = t->getParentTrack()) if (t == &group) return true;
    return false;
}

void setCurve (Transaction& t, Ref ref, const PropertyInfo& property, te::AutomatableParameter& parameter, const std::vector<Curve::Point>& points)
{
    writeCurve (t.project, parameter, points);
    t.changed (ref, property.name + std::string (automationSuffix));
}
}

void takeAutomationAlong (Transaction& t, const std::vector<clips::Clip>& moved, const Shift& shift)
{
    if (shift.distance == 0) return;
    auto& p = t.project;
    std::map<int, std::vector<Part>> owners;
    for (auto& c : moved) if (const int owner = clips::ownerOf (p, c); owner != 0) owners[owner].push_back ({ c.start, c.end() });

    std::map<int, std::vector<Part>> parts;         // by the track that is automated
    for (auto* track : p.tracks())
        for (auto& [owner, list] : owners)
            if (auto& own = parts[Project::numberOf (track->state)]; isIn (*track, *p.track (owner))) own.insert (own.end(), list.begin(), list.end());

    for (auto& [track, list] : parts)
    {
        if (list.empty()) continue;
        const auto together = joined (list);

        for (const auto ref : partsOf (p, { Kind::track, track }))
            for (auto& property : automatedProperties (p, ref))
                if (auto* parameter = parameterOf (p, ref, property))
                    if (const auto curve = readCurve (p, *parameter); ! curve.isFlat())
                        setCurve (t, ref, property, *parameter, join (shifted (curve, together, shift)));
    }
}

Status copyAutomation (Transaction& t, const PropertyRef& from, Ticks start, Ticks end, const PropertyRef& on, Ticks to)
{
    const auto find = [&] (const PropertyRef& value) -> Result<std::pair<PropertyInfo, te::AutomatableParameter*>>
    {
        const auto property = findProperty (t.project, value.ref, value.name);
        if (! property) return property.error();
        if (auto* parameter = parameterOf (t.project, value.ref, *property)) return std::pair { *property, parameter };
        return Error { value.ref.toString() + "." + property->name + " can't be automated" };
    };

    const auto source = find (from), target = find (on);
    if (! source) return source.error();
    if (! target) return target.error();
    if (! source->second->hasAutomationPoints()) return Error { from.ref.toString() + "." + source->first.name + " has no automation" };

    const auto before = readCurve (t.project, *target->second);
    auto copied = readCurve (t.project, *source->second);

    if (source->second != target->second)
    {
        // Another value goes as far up its own scale.
        const auto convert = [&a = source->second->valueRange, &b = target->second->valueRange] (double value) { return (double) b.snapToLegalValue (b.convertFrom0to1 (a.convertTo0to1 (a.getRange().clipValue ((float) value)))); };
        for (auto& point : copied.points) point.value = convert (point.value);
        copied.valueAt = [convert, valueAt = copied.valueAt] (Ticks at) { return convert (valueAt (at)); };
    }

    std::vector<Stretch> stretches;
    if (to > 0) stretches.push_back ({ &before, 0, to, 0 });
    stretches.push_back ({ &copied, start, end, to });
    stretches.push_back ({ &before, to + end - start, restOfSong, to + end - start });
    auto points = join (stretches);
    if (isStepped (target->first, *target->second)) for (auto& point : points) point.bend = notation::hold;
    setCurve (t, on.ref, target->first, *target->second, points);
    return Ok {};
}

Result<Ok> AutomationCopy::run (Transaction& t, const Args& a)
{
    if (! a.to && ! a.on) return Error { "needs to or on" };
    const auto start = t.project.toTicks ({ a.bars.first }), end = t.project.toTicks ({ a.bars.end });
    return copyAutomation (t, a.value, start, end, a.on.value_or (a.value), a.to ? t.project.toTicks (*a.to) : start);
}
}
