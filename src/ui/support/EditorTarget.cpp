#include "EditorTarget.h"
#include "commands/TrackSound.h"

namespace daw::ui
{
bool isDrums (const Project& project, int number)
{
    using Kind = commands::TrackKind;
    const auto* t = project.track (number);
    if (t == nullptr) return false;
    const auto* parent = t->getParentTrack();
    return commands::kindOf (project, *t) == Kind::drums || (parent != nullptr && commands::kindOf (project, *parent) == Kind::drums);
}

const ClipItem* nearestClip (const Scene& scene, Ticks playhead, const std::function<bool (const ClipItem&)>& isMeant)
{
    const auto distance = [=] (const ClipItem& c) { return c.start > playhead ? c.start - playhead : c.end() > playhead ? 0 : playhead - c.end() + 1; };
    const ClipItem* nearest = nullptr;
    for (auto& c : scene.clipList()) if (isMeant (c) && (nearest == nullptr || distance (c) < distance (*nearest))) nearest = &c;
    return nearest;
}

std::optional<NewClip> newClipFor (const Project& project, const Scene& scene, int track, Ticks at, std::optional<TimeRange> loop)
{
    constexpr int block = 8, melodyBars = 4;
    using Kind = commands::TrackKind;

    const auto* played = project.track (track);
    NewClip made { .track = track, .isDrums = isDrums (project, track) };
    if (played == nullptr || (! made.isDrums && commands::kindOf (project, *played) != Kind::melodic)) return {};
    if (const auto* t = scene.track (track); made.isDrums && t != nullptr && t->parent != 0 && isDrums (project, t->parent)) made.track = t->parent;

    const auto& bars = scene.bars();
    const auto barAfter = [&] (Ticks t) { const auto line = bars.startOf (bars.barAt (t)); return line == t ? t : bars.startOf (bars.barAt (t) + 1); };
    const auto songEnd = barAfter (scene.length());
    Ticks end = 0;

    if (loop && loop->end > loop->start) { made.start = loop->start; end = loop->end; }
    else
    {
        made.start = bars.startOf ((bars.barAt (at) - 1) / block * block + 1);
        for (auto& s : scene.sectionList()) if (s.start <= at && at < s.end) { made.start = s.start; end = s.end; }
    }

    // Clips are sorted by start, so one round finds the first gap.
    for (auto& c : scene.clipList())
        if (c.owner == made.track && c.start < made.start + bars.at (made.start).meter.bar() && c.end() > made.start) made.start = barAfter (c.end());

    const auto most = bars.startOf (bars.barAt (made.start) + block) + made.start - bars.startOf (bars.barAt (made.start));
    if (end <= made.start) end = most;
    if (made.start < songEnd) end = std::min (end, songEnd);
    end = std::min (end, most);
    for (auto& c : scene.clipList()) if (c.owner == made.track && c.start > made.start) end = std::min (end, c.start);

    const auto bar = bars.at (made.start).meter.bar();
    made.bar = bar;
    made.length = end - made.start;
    made.loop = std::min (made.length, made.isDrums ? bar : bar * melodyBars);
    return made;
}
}
