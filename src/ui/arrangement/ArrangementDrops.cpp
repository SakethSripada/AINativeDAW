#include "ArrangementCanvas.h"
#include "ui/arrangement/TrackList.h"
#include "ui/browser/Placing.h"

/** What can be dropped on the timeline and on the track headers beside it. */
namespace daw::ui
{
namespace
{
/** The row under a point, or the space below the last one, where a new track would be. */
juce::Rectangle<int> dropArea (const ArrangementLayout& layout, const ArrangementLayout::Row* row, int scrollY, int width)
{
    return { 0, (row != nullptr ? row->y : layout.totalHeight()) - scrollY, width, row != nullptr ? row->height : ArrangementState::trackHeight };
}

std::optional<Drop> withHint (std::optional<juce::String> script, juce::Rectangle<int> area, const juce::String& hint)
{
    return script ? std::optional (Drop { area, hint, std::move (*script) }) : std::nullopt;
}

/** For devices, presets and sounds that a track plays by notes. */
std::optional<Drop> onHeader (const Workspace& w, const TrackItem* t, juce::Rectangle<int> area, const BrowserItems& items)
{
    const auto& item = items.front();
    if (t == nullptr) return withHint (placing::onNewTracks (w, items), area, "Add " + item.name + " on a new track");
    return withHint (placing::onTrack (w, t->number, items), area, describeUse (item, t->name, t->isGroup));
}
}

std::optional<Drop> TrackList::dropAt (juce::Point<int> p, const BrowserItems& items)
{
    const auto* row = layout.rowOrLanesAt (p.y + state.top());
    return onHeader (workspace, row != nullptr ? workspace.scene.track (row->track) : nullptr, dropArea (layout, row, state.top(), getWidth()), items);
}

std::optional<Drop> ArrangementCanvas::dropAt (juce::Point<int> p, const BrowserItems& items)
{
    const auto* row = layout.rowOrLanesAt (p.y + state.top());
    const auto* t = row != nullptr ? workspace.scene.track (row->track) : nullptr;
    auto area = dropArea (layout, row, state.top(), getWidth());
    const auto& item = items.front();
    if (item.kind != BrowserItem::Kind::sound && item.kind != BrowserItem::Kind::midi) return onHeader (workspace, t, area, items);

    // Files from outside come as they are, unless Shift is held.
    auto sounds = items;
    const bool isFromOutside = ! juce::DragAndDropContainer::findParentDragContainerFor (this)->isDragAndDropActive();
    if (isFromOutside && juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())
        for (auto& sound : sounds) sound.isSynced = true;

    const auto at = std::max<Ticks> (0, snapped (state.axis.toTicks (p.x), juce::ModifierKeys::getCurrentModifiers()));
    const auto length = placing::clipLength (workspace, item, at);
    area.setLeft (juce::roundToInt (state.axis.toX (at)));
    area.setWidth (juce::jmax (4, juce::roundToInt (state.axis.pixels (length > 0 ? length : workspace.scene.bar()))));
    const bool isMidi = item.kind == BrowserItem::Kind::midi;
    auto script = placing::asClips (workspace, t != nullptr ? t->number : 0, at, sounds);

    // The first is the one that lands on a track with other clips. A MIDI file brings any number, which have no names.
    if (script && t != nullptr && ! isMidi && state.cutsBelow) *script << "clip.cutUnder(clip1)\n";
    return withHint (std::move (script), area,
                     (t != nullptr ? "Add " + item.name + " to " + t->name : "Add " + item.name + (isMidi ? " on new tracks" : " on a new track"))
                         + (sounds.front().isSynced && ! isMidi ? ", in the song's tempo and key" : ""));
}
}
