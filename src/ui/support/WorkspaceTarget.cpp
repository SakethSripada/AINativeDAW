#include "Workspace.h"
#include "commands/TrackSound.h"

/** What the editors show, which follows from the selection. */
namespace daw::ui
{
namespace
{
template <class Container>
bool has (const Container& list, int number)        { return std::find (list.begin(), list.end(), number) != list.end(); }
}

EditorTarget Workspace::targetOf (const ClipItem& c, int track) const
{
    // The master and the rows of a drum pattern show the clip of something else.
    const auto* p = scene.pattern (c.pattern);
    EditorTarget found { .track = p != nullptr && has (p->channels, track) ? track : c.owner, .clip = c.number, .pattern = c.pattern };
    if (found.track != c.owner) found.drum = DrumRow { found.track };
    return found;
}

EditorTarget Workspace::targetOf (const NewClip& made, int track) const
{
    EditorTarget found { .track = track, .clip = newNumber, .pattern = newNumber, .added = made };
    if (made.track != track) found.drum = DrumRow { track };
    return found;
}

std::optional<NewClip> Workspace::newClipOn (int track, Ticks at) const
{
    const bool isByHand = transport.isLooping() && transport.loopMode() == LoopMode::range;
    const auto range = transport.chosenRange();
    return newClipFor (session.project(), scene, track, at, isByHand ? std::optional (TimeRange { range.start, range.end }) : std::nullopt);
}

EditorTarget Workspace::targetOn (int track) const
{
    const auto playsIt = [&] (const ClipItem& c) { const auto* p = scene.pattern (c.pattern); return c.owner == track || (p != nullptr && playsTrack (*p, track)); };
    if (const auto* c = nearestClip (scene, transport.position(), playsIt)) return targetOf (*c, track);
    if (const auto made = newClipOn (track, transport.position())) return targetOf (*made, track);

    // An older project may have a pattern that no clip plays.
    EditorTarget none { .track = track };
    for (auto& p : scene.patternList()) if (none.pattern == 0 && playsTrack (p, track)) none.pattern = p.number;
    if (none.pattern != 0) return none;

    // A group that plays nothing of its own leaves the editors on one of its tracks.
    const auto isInside = [&] (int number)
    {
        const auto* t = scene.track (number);
        while (t != nullptr && t->number != track) t = scene.track (t->parent);
        return t != nullptr && number != track;
    };
    if (isInside (shown.track)) return shown;
    if (const auto* c = nearestClip (scene, transport.position(), [&] (auto& c) { return isInside (c.owner); })) return targetOf (*c, c->owner);
    return none;
}

View Workspace::viewFor (int track) const
{
    if (isDrums (session.project(), track)) return View::steps;
    const auto* t = session.project().track (track);

    switch (t != nullptr ? commands::kindOf (session.project(), *t) : commands::TrackKind::empty)
    {
        case commands::TrackKind::melodic:
        case commands::TrackKind::audio:    return View::notes;
        case commands::TrackKind::drums:
        case commands::TrackKind::group:
        case commands::TrackKind::returns:
        case commands::TrackKind::empty:    break;
    }

    return View::song;
}

/** For what is about to be selected. Whatever is shown already stays, as long as it belongs to that. */
int Workspace::follow (int track, const std::vector<int>& clips, int pattern)
{
    const auto* one = clips.size() == 1 && clips != selection.clips() ? scene.clip (clips.front()) : nullptr;
    if (one != nullptr && one->number != shown.clip) show (targetOf (*one, track));

    if (one == nullptr && pattern != shown.pattern)
    {
        const auto playsIt = [=] (const ClipItem& c) { return pattern != 0 && c.pattern == pattern; };
        const auto* found = nearestClip (scene, transport.position(), [&] (auto& c) { return playsIt (c) && has (clips, c.number); });
        if (found == nullptr) found = nearestClip (scene, transport.position(), playsIt);

        if (found != nullptr) show (targetOf (*found, track));
        else if (const auto* p = scene.pattern (pattern); p != nullptr) show ({ .track = playsTrack (*p, track) ? track : p->owner, .pattern = pattern });
    }

    // The master plays nothing of its own, so the editors stay where they are.
    if (track != masterChannel && track != shown.track)
    {
        const auto* c = scene.clip (shown.clip);
        const auto* p = scene.pattern (shown.pattern);
        const bool playsIt = p != nullptr ? playsTrack (*p, track) : c != nullptr && c->owner == track;
        show (! playsIt ? targetOn (track) : c == nullptr ? EditorTarget { .track = track, .pattern = p->number } : shown.added ? targetOf (*shown.added, track) : targetOf (*c, track));
    }

    return shown.pattern;
}

/** After a change of the project. */
EditorTarget Workspace::targetNow (int parts)
{
    auto now = shown;

    // Undoing the first note takes the clip away again, and what is left is the same new clip as before.
    if (written && now.clip == written->clip && scene.clip (written->clip) == nullptr) now = targetOf (written->from, now.track);

    if (now.added)
    {
        const auto kept = *now.added;
        if (scene.track (now.track) == nullptr || scene.track (kept.track) == nullptr) return targetOn (selection.track());

        for (auto& c : scene.clipList())
            if (c.owner == kept.track && c.start < kept.end() && c.end() > kept.start)
            {
                written = Written { kept, c.number, c.pattern };
                return targetOf (c, now.track);
            }

        // In another meter other bars are meant.
        if (kept.bar != scene.bars().at (kept.start).meter.bar()) return targetOn (now.track);

        // Another sound may turn a melody into drums, or leave nothing that plays notes.
        if ((parts & (Scene::tracks | Scene::devices)) != 0)
            if (const auto again = newClipOn (now.track, kept.start); ! again || again->isDrums != kept.isDrums || again->track != kept.track) return targetOn (now.track);
        return now;
    }

    if (const auto* c = scene.clip (now.clip)) return targetOf (*c, now.track);
    if (now.clip == 0 && now.pattern != 0 && scene.pattern (now.pattern) != nullptr) return now;
    return targetOn (scene.track (now.track) != nullptr ? now.track : selection.track());
}

/** The scene finds a new clip from now on. */
void Workspace::show (EditorTarget next)
{
    shown = std::move (next);
    if (! shown.added) return scene.setNew ({});

    const auto& made = *shown.added;
    ClipItem clip;
    clip.number = clip.pattern = newNumber;
    clip.owner = made.track;
    clip.start = made.start;
    clip.length = made.length;

    PatternItem pattern;
    pattern.number = newNumber;
    pattern.owner = made.track;
    pattern.length = made.loop;
    pattern.name = "New clip";
    if (auto* t = session.project().track (made.track)) for (auto* channel : Project::channelsOf (*t)) pattern.channels.push_back (Project::numberOf (channel->state));
    scene.setNew (std::pair (std::move (clip), std::move (pattern)));
}

void Workspace::announce()
{
    if (std::exchange (announced, shown) != shown) listeners.call ([] (Listener& l) { l.targetChanged(); });
}

bool Workspace::isSameClip (int pattern, int other) const
{
    return pattern == other || (written && std::minmax (pattern, other) == std::minmax (newNumber, written->pattern) && (! shown.added || *shown.added == written->from));
}

void Workspace::addClip()
{
    const auto* p = scene.pattern (shown.pattern);
    const auto made = newClipOn (p != nullptr ? p->owner : shown.track, transport.position());
    if (! made) return report ({ "choose a track with a sound first" });
    selection.clear();
    show (targetOf (*made, shown.track));
    selection.setPattern (newNumber);
    announce();
}

void Workspace::setLoopOfNewClip (Ticks loop)
{
    if (! shown.added) return;
    auto made = *shown.added;
    made.loop = std::max<Ticks> (1, loop);
    made.length = std::max (made.length, made.loop);
    show (targetOf (made, shown.track));
    announce();
}
}
