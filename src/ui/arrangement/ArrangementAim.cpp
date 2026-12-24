#include "ArrangementCanvas.h"
#include "Blade.h"
#include "ui/support/TimeText.h"

/** What a press would do at the pointer: the line of the slice tool, the outline of the draw tool and the hints. */
namespace daw::ui
{
using Zone = ArrangementLayout::Zone;

void ArrangementCanvas::setBlade (std::optional<BladeLine> line)
{
    if (line == blade) return;
    const auto mark = [this] { if (blade) repaint (state.axis.pixelAt (blade->at) - 1, blade->top - state.top(), 3, blade->bottom - blade->top); };
    mark();
    blade = line;
    mark();
}

std::optional<ArrangementCanvas::BladeLine> ArrangementCanvas::bladeAt (juce::Point<float> p, juce::ModifierKeys mods) const
{
    const auto at = toContent (p.toInt());
    const auto hit = layout.hitTest (at, state.axis);
    if (! hit) return {};
    const auto place = blade::placeIn (hit.block->start, hit.block->end, state.axis.toTicks (p.x), grid (mods), workspace.scene.bars());
    if (! place) return {};
    if (mods.isShiftDown()) return BladeLine { *place, 0, layout.totalHeight() };
    const auto [top, bottom] = ArrangementLayout::heightsOf (*layout.rowAt (at.y), *hit.block);
    return BladeLine { *place, top, bottom };
}

void ArrangementCanvas::showWhatPressDoes (juce::Point<float> p, juce::ModifierKeys mods)
{
    if (timeline.current() != nullptr) return;
    const bool isOnClips = ! isInLane (p.toInt()) && ! mods.isCommandDown();
    setBlade (workspace.tool() == Tool::slice && isOnClips ? bladeAt (p, mods) : std::nullopt);
    setStamp (workspace.tool() == Tool::draw && isOnClips ? stampAt (p, mods) : std::nullopt);
    timeline.say (blade ? "Bar " + barText (workspace.scene, blade->at) : juce::String(), p.toInt());
}

void ArrangementCanvas::toolChanged()
{
    if (isMouseOver()) showWhatPressDoes (getMouseXYRelative().toFloat(), juce::ModifierKeys::getCurrentModifiers());
    else             { setBlade ({}); setStamp ({}); }
}

/** What is under the pointer may be something else now. */
void ArrangementCanvas::aimAgain()
{
    if (timeline.current() != nullptr || (! blade && ! stamp)) return;
    if (isMouseOver()) return showWhatPressDoes (getMouseXYRelative().toFloat(), juce::ModifierKeys::getCurrentModifiers());
    setBlade ({});
    setStamp ({});
    timeline.say ({}, {});
}

void ArrangementCanvas::modifierKeysChanged (const juce::ModifierKeys& mods)
{
    if (isMouseOver()) showWhatPressDoes (getMouseXYRelative().toFloat(), mods);
}

//==============================================================================
Hint ArrangementCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
    if (const auto* drag = timeline.current()) return { drag->describe(), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };

    if (isInLane (p)) return lanes.hintAt (p, mods);

    const auto& scene = workspace.scene;
    const auto time = barText (scene, state.axis.toTicks (p.x));
    const auto hit = layout.hitTest (toContent (p), state.axis);
    const auto* row = layout.rowAt (toContent (p).y);

    if (! hit)
    {
        const auto* track = row != nullptr ? scene.track (row->track) : nullptr;
        const auto subject = (track != nullptr ? track->name + ", " : juce::String()) + "bar " + time;
        if (track == nullptr)                       return { subject, {} };
        if (const auto area = newClipArea(); workspace.tool() == Tool::pointer && area && area->contains (p.toFloat())) return { subject, { { "Double click", "Write in it" } } };
        if (mods.isCommandDown())                   return { subject, { { "Drag", "Select" }, { "Wheel", "Zoom" } } };
        if (const auto offered = newClipArea(); offered && offered->contains (p.toFloat()) && workspace.tool() == Tool::pointer) return { subject, { { "Double click", "Write in it" } } };
        if (workspace.tool() == Tool::draw && stamp && stamp->source != 0) return { subject, { { "Click", "Place a linked copy" }, { "Drag", "Paint several" }, { "Esc", "New clip instead" } } };
        if (workspace.tool() == Tool::draw)         return { subject, { { "Click", "New clip" }, { "Drag", "Paint several" }, { "Alt", "Ignore grid" } } };
        return { subject, { { "Double click", "New clip" }, { "Drag", "Select" }, { "Ctrl wheel", "Zoom" }, { "Middle drag", "Pan" } } };
    }

    const auto* pattern = scene.pattern (hit.block->pattern);
    const auto* clip = scene.clip (hit.block->clip);
    const auto name = pattern != nullptr ? pattern->name : clip != nullptr && clip->audio ? clip->audio->name : juce::String();
    const auto subject = name + ", bar " + barText (scene, hit.block->start)
                       + (pattern != nullptr && pattern->uses > 1 ? ", used " + juce::String (pattern->uses) + " times" : juce::String());

    if (workspace.tool() == Tool::slice)
    {
        if (! blade) return { subject + ", too short to cut", {} };
        return { subject, { { "Click", "Cut at " + barText (scene, blade->at) }, { "Drag down", "Cut several" }, { "Shift", "All tracks" }, { "Alt", "Ignore grid" } } };
    }

    if (mods.isShiftDown())                         return { subject, { { "Drag", "Copy" } } };
    if (mods.isCommandDown())                       return { subject, { { "Click", "Add to selection" } } };
    if (hit.zone == Zone::takes)                    return { subject, { { "Click", "List of takes" } } };
    if (hit.zone == Zone::previousTake)             return { subject, { { "Click", "Previous take" } } };
    if (hit.zone == Zone::nextTake)                 return { subject, { { "Click", "Next take" } } };
    if (hit.zone == Zone::gain)                     return { subject, { { "Drag", "Set gain" }, { "Shift drag", "Fine" } } };
    if (hit.zone == Zone::fadeIn)                   return { subject, { { "Drag", "Fade in" } } };
    if (hit.zone == Zone::fadeOut)                  return { subject, { { "Drag", "Fade out" } } };
    if (hit.zone != Zone::body)                     return { subject, { { "Drag", hit.zone == Zone::end ? "Set end" : "Set start" }, { "Alt drag", "Ignore grid" } } };
    if (workspace.tool() == Tool::draw)             return { subject, { { "Drag", "Move" }, { "Shift drag", "Copy" }, { "Right click", "Delete" } } };
    return { subject, { { "Drag", "Move" }, { "Drag edge", "Trim" }, { "Shift drag", "Copy" }, { "Double click", "Edit" }, { "Right click", "Menu" } } };
}
}
