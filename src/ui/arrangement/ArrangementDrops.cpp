#include "ArrangementCanvas.h"
#include "ui/arrangement/TrackList.h"
#include "ui/library/Placing.h"
#include "ui/support/WindowServices.h"

/** What can be dropped on the timeline and on the track headers beside it. */
namespace daw::ui
{
namespace
{
constexpr int edgeHeight = 6, stripHeight = 30;
constexpr double wideBar = 160;             // pixels from which on a beat is easy to aim at

/** Under the last row, or over the bottom of the view if the rows go on below it. */
juce::Rectangle<int> stripFor (const ArrangementLayout& layout, int scrollY, juce::Rectangle<int> view)
{
    const int y = juce::jlimit (0, juce::jmax (0, view.getHeight() - stripHeight), layout.totalHeight() - scrollY);
    return { 0, y, view.getWidth(), stripHeight };
}

/** What is under a point, for headers and lanes alike. */
struct Spot
{
    placing::Place place;
    juce::Rectangle<int> row, gap;

    Spot (const ArrangementLayout& layout, juce::Point<int> p, int scrollY, juce::Rectangle<int> view, placing::Place::Where onRow)
    {
        const auto strip = stripFor (layout, scrollY, view);
        const auto* at = strip.contains (p) ? nullptr : layout.rowOrLanesAt (p.y + scrollY);
        row = gap = strip;
        if (at == nullptr) return;

        row = { 0, at->y - scrollY, view.getWidth(), at->height };
        const bool isBetween = p.y > row.getBottom() - edgeHeight && p.y <= at->end() - scrollY;
        place = { isBetween ? placing::Place::Where::below : onRow, at->track };
        gap = { 0, at->end() - scrollY - 3, view.getWidth(), 6 };
    }
};
}

juce::Rectangle<int> TrackList::newTrackStrip() const           { return stripFor (layout, state.top(), getLocalBounds()); }
juce::Rectangle<int> ArrangementCanvas::newTrackStrip() const   { return stripFor (layout, state.top(), getLocalBounds()); }

std::optional<Drop> TrackList::dropAt (juce::Point<int> p, const LibraryItems& items)
{
    const Spot spot (layout, p, state.top(), getLocalBounds(), placing::Place::Where::header);
    return placing::toDrop (placing::plan (workspace, items, spot.place), spot.row, spot.gap);
}

std::optional<Drop> ArrangementCanvas::dropAt (juce::Point<int> p, const LibraryItems& items)
{
    Spot spot (layout, p, state.top(), getLocalBounds(), placing::Place::Where::lane);
    spot.place.at = std::max<Ticks> (0, snapped (state.axis.toTicks (p.x), juce::ModifierKeys::getCurrentModifiers()));

    // Files from outside come as they are, unless Shift is held.
    auto dropped = items;
    if (! servicesOf (*this).isCarrying() && juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())
        for (auto& item : dropped) item.isSynced = true;

    auto plan = placing::plan (workspace, dropped, spot.place);

    // Whole bars belong on a bar. Where the grid follows the zoom, closer views and Alt still place them anywhere.
    const auto& bars = workspace.scene.bars();
    const auto bar = bars.snap (spot.place.at, workspace.scene.bar());
    if (bar != spot.place.at && state.grid == adaptiveGrid && ! juce::ModifierKeys::getCurrentModifiers().isAltDown() && state.axis.pixels (workspace.scene.bar()) < wideBar)
    {
        // Asked there, because what keeps the song's time is shorter where it starts between bars.
        spot.place.at = bar;
        auto onBar = placing::plan (workspace, dropped, spot.place);
        const auto end = onBar.start + onBar.length;
        if (onBar.length > 0 && bars.startOf (bars.barAt (end)) == end) plan = std::move (onBar);
    }
    const bool isOnRow = ! plan.script.contains ("track1");

    // The first is the one that lands on a track with other clips. A MIDI file brings any number, which have no names.
    if (isOnRow && plan.script.contains ("clip1 = ")) plan.script << (state.cutsBelow ? "clip.cutUnder(clip1)\n" : "clip.trim(clip1, over=fade)\n");
    const auto clip = (isOnRow ? spot.row : spot.gap.withHeight (juce::jmax (spot.gap.getHeight(), stripHeight)))
                          .withX (juce::roundToInt (state.axis.toX (plan.start))).withWidth (juce::jmax (4, juce::roundToInt (state.axis.pixels (plan.length))));
    return placing::toDrop (plan, spot.row, spot.gap, plan.length > 0 ? clip : juce::Rectangle<int>());
}
}
