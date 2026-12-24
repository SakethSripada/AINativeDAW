#include "TrackList.h"
#include "commands/TrackCommands.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/TrackActions.h"
#include <algorithm>

/** Dragging rows to another place in the list, or into and out of groups. The project follows at once,
    so the others make room while the ones that are held stay at the pointer. */
namespace daw::ui
{
void TrackList::beginMoving (const juce::MouseEvent& e)
{
    const auto& scene = workspace.scene;
    Moving m;
    m.tracks = trackactions::outermost (scene, trackactions::chosen (workspace, pressed.track));

    const auto isMoved = [&] (int number)
    {
        for (const auto* t = scene.track (number); t != nullptr; t = scene.track (t->parent))
            if (std::find (m.tracks.begin(), m.tracks.end(), t->number) != m.tracks.end()) return true;
        return false;
    };

    // A group that has only drums in it on the way must not fold under the hand, nor open.
    for (auto& t : scene.trackList()) if (t.isGroup) state.folded[t.number] = layout.isFolded (t.number);

    // Where the rows would be without the moved ones, and which of those the first was below.
    int heightAbove = 0, last = 0;
    bool isFound = false, isApart = false, wasOther = false;

    for (auto& row : layout.settledRows())
    {
        const auto* t = scene.track (row.track);
        if (t == nullptr) continue;                     // the master

        if (isMoved (row.track))
        {
            if (! isFound) { m.home = { last, t->depth }; m.depth = t->depth; }
            else isApart = isApart || wasOther;
            wasOther = false;
            isFound = true;
            if (row.track == pressed.track) m.grabbedAt = heightAbove + e.getMouseDownY() + state.top() - row.y;
            heightAbove += row.end() - row.y;
            m.rows.push_back (row.track);
        }
        else
        {
            const bool isOpen = t->isGroup && ! layout.isFolded (row.track);
            m.others.push_back ({ row.track, t->parent, t->depth, row.end() - row.y, isOpen });
            last = row.track;
            wasOther = true;
        }
    }

    if (isApart) m.home = { -1, -1 };       // putting them together is a change wherever that is
    m.place = m.home;
    moving = std::move (m);
}

/** Below the others whose middle the top of the held rows has passed. Between two that are at different
    depths, the hand decides by going left or right. */
TrackList::Moving::Place TrackList::placeFor (int top, int depth) const
{
    const auto& others = moving->others;
    std::size_t count = 0;
    for (int y = 0; count < others.size() && top > y + others[count].height / 2; y += others[count++].height) {}

    const auto* above = count > 0 ? &others[count - 1] : nullptr;
    const auto* below = count < others.size() ? &others[count] : nullptr;
    const int deepest = above == nullptr ? 0 : above->depth + (above->isOpenGroup ? 1 : 0), least = below != nullptr ? juce::jmin (below->depth, deepest) : 0;
    return { above != nullptr ? above->track : 0, juce::jlimit (least, deepest, depth) };
}

void TrackList::dragRows (const juce::MouseEvent& e)
{
    if (! moving)
    {
        if (! isRealDrag (e) || e.mods.isCommandDown() || e.mods.isShiftDown()) return;
        beginMoving (e);
    }

    constexpr float perLevel = 24.0f;       // pixels sideways
    const int top = e.y + state.top() - moving->grabbedAt;
    layout.lift (moving->rows, top);

    const auto place = placeFor (top, moving->depth + (int) (e.getOffsetFromDragStart().toFloat().x / perLevel));

    if (std::exchange (moving->place, place) != place)
    {
        change.reset();                     // back to where it began, which is also a place

        if (place != moving->home)
        {
            commands::TrackMove::Args args;
            for (int n : moving->tracks) args.tracks.push_back ({ n });
            const auto find = [&] (int track) { return std::find_if (moving->others.begin(), moving->others.end(), [=] (auto& o) { return o.track == track; }); };

            if (auto above = find (place.above); above != moving->others.end())
            {
                if (place.depth > above->depth) { args.in = TrackRef { above->track }; args.top = true; }
                else
                {
                    while (above->depth > place.depth) above = find (above->parent);
                    args.after = TrackRef { above->track };
                }
            }

            change.emplace (workspace, moving->tracks.size() == 1 ? "Move track" : "Move tracks");
            if (const auto done = change->update<commands::TrackMove> (args); ! done) workspace.report (done.error());
        }
    }

    if (onRowsMoved) onRowsMoved();
}
}
