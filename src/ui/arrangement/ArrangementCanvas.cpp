#include "ArrangementCanvas.h"
#include "commands/PatternCommands.h"
#include "ui/arrangement/ArrangementDrags.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
using Block = ArrangementLayout::Block;
using Zone = ArrangementLayout::Zone;

ArrangementCanvas::ArrangementCanvas (Workspace& w, ArrangementState& s, ArrangementLayout& l, const LaneValues& values)
    : workspace (w), state (s), layout (l), timeline (*this, s.axis, s.scrollY, ArrangementState::finest, ArrangementState::coarsest), lanes (*this, values)
{
    setOpaque (true);
    timeline.keepPicture();
    setTitle ("Timeline");
    painter.waveforms.onLoaded = [this] { repaintBlocks ([] (auto& b) { return b.isAudio; }); };
}

Ticks ArrangementCanvas::grid (juce::ModifierKeys mods) const                   { return mods.isAltDown() ? 0 : state.step (workspace.scene.bar()); }

Ticks ArrangementCanvas::snapped (Ticks t, juce::ModifierKeys mods) const
{
    const auto step = grid (mods);
    if (step == 0) return std::max<Ticks> (0, t);
    const auto line = std::max<Ticks> (0, workspace.scene.bars().snap (t, step));
    const auto place = places.near (t, state.axis);
    return place && std::abs (*place - t) < std::abs (line - t) ? *place : line;
}

/** What a drag may stick to besides the grid. The clips that it moves are selected by now. */
void ArrangementCanvas::collectPlaces()
{
    places.clear();
    for (auto& c : workspace.scene.clipList())
        if (! workspace.selection.hasClip (c.number)) { places.add (c.start); places.add (c.end()); }
    for (auto& s : workspace.scene.sectionList()) { places.add (s.start); places.add (s.end); }
    const auto loop = workspace.transport.loopRange();
    if (loop.end > loop.start) { places.add (loop.start); places.add (loop.end); }
    if (! workspace.transport.isPlaying()) places.add (workspace.transport.position());
}

//==============================================================================
juce::Rectangle<float> ArrangementCanvas::areaOf (const ArrangementLayout::Row& row, const Block& block) const
{
    // Whole pixels: a soft edge on every clip costs time and looks blurred. The pixel between
    // two clips is the one of the grid line.
    const auto left = (float) state.axis.pixelAt (block.start) + 1.0f, right = (float) state.axis.pixelAt (block.end);
    const auto area = juce::Rectangle<float>::leftTopRightBottom (left, (float) (row.y - state.top()) + 2.0f,
                                                                  juce::jmax (left + 1.0f, right), (float) (row.bottom() - state.top()) - 3.0f);

    if (block.type == Block::Type::summary)
    {
        const auto step = area.getHeight() / block.slots;
        const auto top = std::round (area.getY() + step * block.slot);
        return area.withTop (top).withHeight (juce::jmax (1.0f, std::round (step) - 1.0f));
    }

    return area;
}

//==============================================================================
int ArrangementCanvas::frame (double seconds)
{
    timeline.follow (state.axis.toX (workspace.transport.position()), workspace.transport.isPlaying());
    timeline.frame (seconds);

    const int x = state.axis.pixelAt (workspace.transport.position());
    if (const bool isRecording = workspace.recording.isRecording(); std::exchange (wasRecording, isRecording) != isRecording) repaint();
    if (x == playheadX) return x;

    // While recording, everything between the two places has to be filled in, and what was the
    // rounded end before.
    if (wasRecording) repaint (juce::jmin (x, playheadX) - 12, 0, std::abs (x - playheadX) + 14, getHeight());
    const auto repaintPlayhead = [this] { repaint (playheadX - playheadGlow, 0, 2 * playheadGlow + 1, getHeight()); };
    repaintPlayhead();
    playheadX = x;
    repaintPlayhead();
    return x;
}

//==============================================================================
void ArrangementCanvas::repaintBlock (const ArrangementLayout::Row& row, const Block& block)
{
    const auto area = areaOf (row, block);
    if (area.getRight() >= 0.0f && area.getX() <= (float) getWidth()) repaint (area.getSmallestIntegerContainer().expanded (2));
}

template <class Wanted>
void ArrangementCanvas::repaintBlocks (Wanted&& isWanted)
{
    for (auto& row : layout.rows())
        if (row.bottom() > state.top() && row.y < state.top() + getHeight())
            for (auto& block : layout.blocks (layout.indexOf (row)))
                if (isWanted (block)) repaintBlock (row, block);
}

void ArrangementCanvas::viewMoved()
{
    const auto moved = timeline.movePicture();
    if (! moved) return;
    playheadX += moved->x;
    if (workspace.scene.clipList().empty()) return repaint();
    if (moved->x == 0) return;

    // The name of a clip that begins before the view stays at the edge.
    juce::Rectangle<int> names;
    for (auto& row : layout.rows())
        for (auto& block : layout.blocks (layout.indexOf (row)))
        {
            const int left = state.axis.pixelAt (block.start), right = state.axis.pixelAt (block.end), y = row.y - state.top();
            if (left >= juce::jmax (0, moved->x)) break;
            if (juce::jmax (right, right - moved->x) <= 0 || y >= getHeight() || y + row.height <= 0) continue;
            names = names.getUnion ({ 0, y, juce::jmin (juce::jmax (right, right - moved->x), ClipPainter::widestName + std::abs (moved->x)), clipBandHeight + 4 });
        }
    repaint (names);
}

void ArrangementCanvas::clipsChanged()
{
    const auto before = std::exchange (drawnBlocks, layout.allBlocks());
    if (std::exchange (drawnRows, layout.rows()) != drawnRows || before.size() != drawnBlocks.size()) return repaint();

    const auto hasClips = [] (auto& lists) { return std::any_of (lists.begin(), lists.end(), [] (auto& l) { return ! l.empty(); }); };
    if (hasClips (before) != hasClips (drawnBlocks)) return repaint();        // an empty song says so

    std::vector<Block> changed;
    for (std::size_t i = 0; i < before.size(); ++i)
    {
        if (before[i] == drawnBlocks[i]) continue;
        auto old = before[i], now = drawnBlocks[i];
        std::sort (old.begin(), old.end());
        std::sort (now.begin(), now.end());
        changed.clear();
        std::set_symmetric_difference (old.begin(), old.end(), now.begin(), now.end(), std::back_inserter (changed));
        for (auto& block : changed) repaintBlock (drawnRows[i], block);
    }
}

void ArrangementCanvas::repaintLanes()
{
    for (auto& lane : layout.lanes()) repaint (0, lane.y - state.top(), getWidth(), ArrangementState::laneHeight);
}

void ArrangementCanvas::selectionChanged()
{
    const auto before = std::exchange (drawnSelection, workspace.selection.clips());

    if (const int track = std::exchange (drawnTrack, workspace.selection.track()); track != drawnTrack)
        for (int number : { track, drawnTrack })
            if (const auto* row = layout.rowOf (number)) repaint (0, row->y - state.top(), getWidth(), row->height);

    if (before == drawnSelection) return;
    std::set<int> changed;
    for (int n : before)            changed.insert (n);
    for (int n : drawnSelection)    if (! changed.insert (n).second) changed.erase (n);
    repaintBlocks ([&] (const Block& b) { return changed.count (b.clip) > 0; });
}

void ArrangementCanvas::setDropLine (std::optional<Ticks> t)
{
    const auto mark = [this] { if (dropLine) repaint (state.axis.pixelAt (*dropLine) - 1, 0, 3, getHeight()); };
    if (t == dropLine) return;
    mark();
    dropLine = t;
    mark();
}

void ArrangementCanvas::setMarquee (juce::Rectangle<int> area)
{
    if (area == marquee) return;
    repaint (marquee.translated (0, -state.top()).expanded (2));
    marquee = area;
    repaint (marquee.translated (0, -state.top()).expanded (2));
}

//==============================================================================
void ArrangementCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr) return;        // another button during a drag

    if (e.mods.isPopupMenu() && ! isInLane (e.getPosition()) && workspace.tool() != Tool::draw)
    {
        const auto hit = layout.hitTest (toContent (e.getPosition()), state.axis);
        if (! hit) return;
        if (! workspace.selection.hasClip (hit.block->clip)) workspace.selection.selectClip (hit.block->clip, layout.rowAt (toContent (e.getPosition()).y)->track, hit.block->pattern);
        if (onClipMenu) onClipMenu (hit.block->clip, state.axis.toTicks (e.x));
        return;
    }

    auto drag = beginDrag (e);
    if (drag == nullptr) return;
    collectPlaces();
    timeline.press (std::move (drag), e);
    if (const auto* held = timeline.current()) setMouseCursor (held->cursor());
}

std::unique_ptr<CanvasDrag> ArrangementCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown()) return timeline.makePanDrag (e);
    if (isInLane (e.getPosition())) return lanes.beginDrag (e);
    if (e.mods.isPopupMenu())        return makeEraseDrag (*this);

    const auto hit = layout.hitTest (toContent (e.getPosition()), state.axis);
    const auto* row = layout.rowAt (toContent (e.getPosition()).y);
    if (row != nullptr && ! hit) workspace.selectTrack (row->track);
    if (row != nullptr && row->track == masterChannel) return nullptr;      // it has no clips

    if (hit && e.mods.isCommandDown())
    {
        workspace.selection.toggleClip (hit.block->clip, row->track, hit.block->pattern);
        return nullptr;
    }

    if (e.mods.isCommandDown())                                 return makeMarqueeDrag (*this, e);
    if (hit && workspace.tool() == Tool::slice)                 return makeSliceDrag (*this, hit.block->clip);
    if (hit && workspace.tool() == Tool::mute)                  return makeMuteDrag (*this, hit.block->clip);

    if (hit)
    {
        if (! workspace.selection.hasClip (hit.block->clip)) workspace.selection.selectClip (hit.block->clip, row->track, hit.block->pattern);
        else { workspace.selection.setTrack (row->track); workspace.selection.setPattern (hit.block->pattern); }

        switch (hit.zone)
        {
            case Zone::body:                        return makeMoveDrag (*this, hit.block->clip, e);
            case Zone::start: case Zone::end:       return makeTrimDrag (*this, hit.block->clip, hit.zone == Zone::end);
            case Zone::fadeIn: case Zone::fadeOut:  return makeFadeDrag (*this, hit.block->clip, hit.zone == Zone::fadeOut);
            case Zone::gain:                        return makeGainDrag (*this, hit.block->clip);
            case Zone::takes:                       if (onTakeMenu) onTakeMenu (hit.block->clip); return nullptr;
            case Zone::previousTake:
            case Zone::nextTake:                    stepTake (*hit.block, hit.zone == Zone::nextTake ? 1 : -1); return nullptr;
        }
    }

    if (workspace.tool() == Tool::draw && row != nullptr)       return makeDrawDrag (*this, row->track, state.axis.toTicks (e.x), true);
    return makeMarqueeDrag (*this, e);
}

/** To the next take, and from the last to the first. */
void ArrangementCanvas::stepTake (const Block& block, int by)
{
    const auto [chosen, count] = block.take;
    workspace.setProperty ({ Kind::clip, block.clip }, "take", juce::String ((chosen - 1 + by + count) % count + 1));
}

void ArrangementCanvas::mouseDrag (const juce::MouseEvent& e)        { timeline.drag (e); }

void ArrangementCanvas::mouseUp (const juce::MouseEvent& e)
{
    timeline.release (e);
    places.clear();
    mouseMove (e);
}

bool ArrangementCanvas::cancelDrag()
{
    if (! timeline.cancel()) return false;
    places.clear();
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

void ArrangementCanvas::setHovered (const ArrangementLayout::Hit& hit)
{
    const int clip = hit ? hit.block->clip : 0;
    if (clip == hoveredClip) return;
    const int clipBefore = std::exchange (hoveredClip, clip), patternBefore = std::exchange (hoveredPattern, hit ? hit.block->pattern : 0);
    if (const auto* p = workspace.scene.pattern (hoveredPattern); p == nullptr || p->uses < 2) hoveredPattern = 0;

    // The two clips, and the others that play the same pattern as one of them.
    repaintBlocks ([&] (const Block& b)
    {
        return b.clip == clipBefore || b.clip == hoveredClip
                || (patternBefore != hoveredPattern && b.pattern != 0 && (b.pattern == patternBefore || b.pattern == hoveredPattern));
    });
}

void ArrangementCanvas::mouseMove (const juce::MouseEvent& e)
{
    if (lanes.setHovered (lanes.hitTest (e.getPosition()))) repaintLanes();
    if (isInLane (e.getPosition())) { setHovered ({}); return setMouseCursor (lanes.cursorAt (e.getPosition())); }

    const auto hit = layout.hitTest (toContent (e.getPosition()), state.axis);
    setHovered (hit);
    const auto tool = workspace.tool();
    const bool isOnTakes = hit.zone == Zone::takes || hit.zone == Zone::previousTake || hit.zone == Zone::nextTake;
    setMouseCursor (hit && tool != Tool::slice && tool != Tool::mute && hit.zone == Zone::gain ? juce::MouseCursor::UpDownResizeCursor
                    : hit && tool != Tool::slice && tool != Tool::mute && hit.zone != Zone::body && ! isOnTakes ? juce::MouseCursor::LeftRightResizeCursor
                    : hit && tool == Tool::slice ? juce::MouseCursor::IBeamCursor
                    : ! hit && tool == Tool::draw ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
}

void ArrangementCanvas::mouseExit (const juce::MouseEvent&)
{
    if (timeline.current() != nullptr) return;
    setHovered ({});
    if (lanes.setHovered ({})) repaintLanes();
}

void ArrangementCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown() && isInLane (e.getPosition()))
    {
        cancelDrag();
        return lanes.doubleClick (e);
    }

    if (! e.mods.isLeftButtonDown() || workspace.tool() != Tool::pointer) return;
    cancelDrag();
    const auto p = toContent (e.getPosition());
    const auto* row = layout.rowAt (p.y);
    if (row == nullptr || row->track == masterChannel) return;

    if (const auto hit = layout.hitTest (p, state.axis))
    {
        const auto* pattern = workspace.scene.pattern (hit.block->pattern);     // none for audio, which the notes editor shows too
        Destination to { .view = workspace.viewFor (row->track), .track = row->track, .clip = hit.block->clip };
        if (const auto* clip = workspace.scene.clip (hit.block->clip); clip != nullptr && pattern != nullptr)
        {
            // Where the pointer is in the clip, or what is heard while it plays.
            const auto at = workspace.positionInPattern (pattern->number).value_or (state.axis.toTicks (e.x) - clip->start + clip->offset);
            to.range = { at, at };
        }
        return workspace.open (to);
    }

    const auto area = newClipArea();
    const bool isOnNewClip = area && area->contains (e.position);
    if (auto added = isOnNewClip ? nullptr : makeDrawDrag (*this, row->track, state.axis.toTicks (e.x), false))
    {
        added->move (e);
        added->finish();
    }

    workspace.open ({ .view = workspace.viewFor (row->track) });
}

//==============================================================================
void ArrangementCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! timeline.wheel (e, wheel)) juce::Component::mouseWheelMove (e, wheel);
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
        if (const auto area = newClipArea(); area && area->contains (p.toFloat())) return { subject, { { "Double click", "Write in it" } } };
        if (mods.isCommandDown())                   return { subject, { { "Drag", "Select" }, { "Wheel", "Zoom" } } };
        if (workspace.tool() == Tool::draw)         return { subject, { { "Click", "Add clip" }, { "Drag", "Set length" }, { "Alt", "Ignore grid" } } };
        return { subject, { { "Double click", "New clip" }, { "Drag", "Select" }, { "Ctrl wheel", "Zoom" }, { "Middle drag", "Pan" } } };
    }

    const auto* pattern = scene.pattern (hit.block->pattern);
    const auto* clip = scene.clip (hit.block->clip);
    const auto name = pattern != nullptr ? pattern->name : clip != nullptr && clip->audio ? clip->audio->name : juce::String();
    const auto subject = name + ", bar " + barText (scene, hit.block->start)
                       + (pattern != nullptr && pattern->uses > 1 ? ", used " + juce::String (pattern->uses) + " times" : juce::String());

    if (workspace.tool() == Tool::slice)            return { subject, { { "Click", "Cut at " + barText (scene, snapped (state.axis.toTicks (p.x), mods)) }, { "Alt", "Ignore grid" } } };
    if (workspace.tool() == Tool::mute)             return { subject, { { "Click", "Mute" }, { "Drag", "Mute several" } } };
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
