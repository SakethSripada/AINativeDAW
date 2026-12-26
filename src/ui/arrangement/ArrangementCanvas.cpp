#include "ArrangementCanvas.h"
#include "commands/PatternCommands.h"
#include "ui/arrangement/ArrangementDrags.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
using Block = ArrangementLayout::Block;
using Zone = ArrangementLayout::Zone;

ArrangementCanvas::ArrangementCanvas (Workspace& w, ArrangementState& s, ArrangementLayout& l, const LaneValues& values)
    : workspace (w), state (s), layout (l), timeline (*this, s.axis, s.scrollY, ArrangementState::finest, ArrangementState::coarsest), lanes (*this, values), offer (w)
{
    setOpaque (true);
    timeline.keepPicture();
    setTitle ("Timeline");
    addChildComponent (offer);
    offer.onChanged = [this] { placeOffer(); };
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

Ticks ArrangementCanvas::snappedClip (Ticks t, juce::ModifierKeys mods) const
{
    constexpr double barReach = 11;         // pixels; the grid's lines are never this close
    const auto line = snapped (t, mods);
    if (state.grid != adaptiveGrid || mods.isAltDown()) return line;
    if (const auto place = places.near (t, state.axis); place && *place == line) return line;
    const auto bar = std::max<Ticks> (0, workspace.scene.bars().snap (t, workspace.scene.bar()));
    return state.axis.pixels (std::abs (bar - t)) <= barReach ? bar : line;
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
juce::Rectangle<float> ArrangementCanvas::areaOf (const ArrangementLayout::Row& row, const Block& block, const TimeAxis& axis) const
{
    // Whole pixels: a soft edge on every clip costs time and looks blurred. The pixel between
    // two clips is the one of the grid line.
    const int left = axis.pixelAt (block.start) + 1, right = axis.pixelAt (block.end);
    const auto [top, bottom] = ArrangementLayout::heightsOf (row, block);
    return juce::Rectangle<int>::leftTopRightBottom (left, top - state.top(), juce::jmax (left + 1, right), bottom - state.top()).toFloat();
}

//==============================================================================
int ArrangementCanvas::frame (double seconds)
{
    timeline.follow (state.axis.toX (workspace.transport.position()), workspace.transport.isPlaying());
    timeline.frame (seconds);
    offer.frame (seconds);

    if (carried && carried->distance.isMoving())
    {
        repaintCarried();
        carried->distance.step (seconds > 0 ? carrySteps.next (seconds) : 0.0, state.axis.ticksPerPixel * 0.5);
        repaintCarried();
    }
    else carrySteps.rest();

    const bool isAnyLit = std::any_of (lights.begin(), lights.end(), [] (auto& l) { return l.second.isMoving(); });
    if (motion.isEmpty() && ! isAnyLit) motionSteps.rest();
    else
    {
        const double step = motionSteps.next (seconds);
        motion.step (step, state.axis, state.top(), [this] (juce::Rectangle<int> area) { repaint (area.expanded (2)); });
        if (isAnyLit) stepLights (step);
    }

    const int x = state.axis.pixelAt (workspace.transport.position());
    if (const bool isRecording = workspace.recording.isRecording(); std::exchange (wasRecording, isRecording) != isRecording) repaint();
    const bool haveNotesChanged = wasRecording && workspace.recording.heard().update();
    if (haveNotesChanged)                       // the others may move closer together for one that is higher or lower
        for (auto& row : layout.rows()) if (workspace.recording.isArmed (row.track)) repaint (0, row.y - state.top(), getWidth(), row.height);
    if (x == playheadX) return x;

    // While recording, everything between the two places has to be filled in, and what was the
    // rounded end before. The picture of a sound comes a little after it.
    if (wasRecording)
    {
        const int late = 12 + juce::roundToInt (state.axis.pixels (workspace.scene.tempoAt (workspace.transport.position()) / 60.0 * 0.4 * notation::ticksPerBeat));
        repaint (juce::jmin (x, playheadX) - late, 0, std::abs (x - playheadX) + late + 2, getHeight());
    }
    const auto repaintPlayhead = [this] { repaint (playheadX - playheadGlow, 0, 2 * playheadGlow + 1, getHeight()); };
    repaintPlayhead();
    playheadX = x;
    repaintPlayhead();
    return x;
}

//==============================================================================
void ArrangementCanvas::repaintBlock (const ArrangementLayout::Row& row, const Block& block)
{
    auto area = areaOf (row, block);
    if (block.take.count > 1)       // which is said beside a short one
        area = area.withLeft (juce::jmin (area.getX(), (float) state.axis.pixelAt (block.takesIn.start))).withRight (juce::jmax (area.getRight(), (float) state.axis.pixelAt (block.takesIn.end)));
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
    aimAgain();
    placeOffer();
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
    aimAgain();
    placeOffer();
    const auto before = std::exchange (drawnBlocks, layout.allBlocks());
    const auto rowsBefore = std::exchange (drawnRows, layout.rows());
    const auto hasClips = [] (auto& lists) { return std::any_of (lists.begin(), lists.end(), [] (auto& l) { return ! l.empty(); }); };

    // An empty song says so.
    if (rowsBefore != drawnRows || hasClips (before) != hasClips (drawnBlocks))
    {
        motion.clear();
        return repaint();
    }

    std::map<ClipMotion::Key, ClipMotion::Change> changes;

    for (std::size_t i = 0; i < before.size(); ++i)
    {
        if (before[i] == drawnBlocks[i]) continue;
        std::vector<const Block*> old, now;
        for (auto& b : before[i])      old.push_back (&b);
        for (auto& b : drawnBlocks[i]) now.push_back (&b);
        const auto isLess = [] (const Block* a, const Block* b) { return *a < *b; };
        std::sort (old.begin(), old.end(), isLess);
        std::sort (now.begin(), now.end(), isLess);

        const auto forOnly = [&] (auto& these, auto& others, auto&& use)
        {
            std::vector<const Block*> only;
            std::set_difference (these.begin(), these.end(), others.begin(), others.end(), std::back_inserter (only), isLess);
            for (const auto* b : only) use (*b);
        };
        forOnly (old, now, [&] (const Block& b) { auto& c = changes[ClipMotion::Key::of (b)]; c.before = &b; c.rowBefore = &drawnRows[i]; });
        forOnly (now, old, [&] (const Block& b) { auto& c = changes[ClipMotion::Key::of (b)]; c.now = &b; c.rowNow = &drawnRows[i]; });
    }

    // What a drag carries is at its place already, whatever the project says about it.
    if (carried)
    {
        for (auto& [key, c] : changes)
        {
            if (c.before != nullptr) repaintBlock (*c.rowBefore, *c.before);
            if (c.now != nullptr)    repaintBlock (*c.rowNow, *c.now);
        }
        return;
    }

    std::vector<ClipMotion::Change> moved;

    for (auto& [key, c] : changes)
    {
        if (c.before != nullptr) repaintBlock (*c.rowBefore, *c.before);
        if (c.now != nullptr)    repaintBlock (*c.rowNow, *c.now);

        // One that only looks different stays where it is.
        const bool hasPlace = c.before != nullptr && c.now != nullptr && c.before->start == c.now->start && c.before->end == c.now->end
                               && ArrangementLayout::heightsOf (*c.rowBefore, *c.before) == ArrangementLayout::heightsOf (*c.rowNow, *c.now);
        if (! hasPlace || motion.find (c.now != nullptr ? *c.now : *c.before) != nullptr) moved.push_back (c);
    }

    motion.begin (moved, workspace.session.isInGesture() ? motion::time::snap : motion::time::travel,
                  [this] (auto& m) { repaint (m.area (state.axis, state.top()).expanded (2)); });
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
            if (const auto* row = layout.rowShowing (number)) repaint (0, row->y - state.top(), getWidth(), row->height);

    aimAgain();
    if (before == drawnSelection) return;
    std::set<int> changed;
    for (int n : before)            changed.insert (n);
    for (int n : drawnSelection)    if (! changed.insert (n).second) changed.erase (n);
    repaintBlocks ([&] (const Block& b) { return changed.count (b.clip) > 0; });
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
    setStamp ({});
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
    if (hit && workspace.tool() == Tool::slice)                 return makeSliceDrag (*this, e);
    if (! hit && workspace.tool() == Tool::slice && layout.hitTest (toContent (e.getPosition()), state.axis, true))
    {
        workspace.report ({ "unfold the group to cut the clips in it" });
        return nullptr;
    }

    if (hit)
    {
        const auto selected = workspace.selection.clips();
        if (! workspace.selection.hasClip (hit.block->clip)) workspace.selection.selectClip (hit.block->clip, row->track, hit.block->pattern);
        else { workspace.selection.setTrack (row->track); workspace.selection.setPattern (hit.block->pattern); }

        switch (hit.zone)
        {
            case Zone::body:                        return makeMoveDrag (*this, hit.block->clip, e, selected);
            case Zone::start: case Zone::end:       return makeTrimDrag (*this, hit.block->clip, hit.zone == Zone::end);
            case Zone::fadeIn: case Zone::fadeOut:  return makeFadeDrag (*this, hit.block->clip, hit.zone == Zone::fadeOut);
            case Zone::gain:                        return makeGainDrag (*this, hit.block->clip);
            case Zone::takes:                       if (onTakeMenu) onTakeMenu (hit.block->clip); return nullptr;
            case Zone::previousTake:
            case Zone::nextTake:                    stepTake (*hit.block, hit.zone == Zone::nextTake ? 1 : -1); return nullptr;
        }
    }

    if (workspace.tool() == Tool::draw && row != nullptr)
    {
        if (const auto place = stampAt (e.position, e.mods)) return makePaintDrag (*this, *place);
        workspace.report ({ "add a track to the group first; its clips play the tracks in it" });
        return nullptr;
    }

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

void ArrangementCanvas::stepLights (double seconds)
{
    std::set<int> changed;
    for (auto& [clip, light] : lights)
        if (light.isMoving()) { light.step (seconds, 0.05); changed.insert (clip); }
    repaintBlocks ([&] (const Block& b) { return changed.count (b.clip) > 0; });
    std::erase_if (lights, [] (auto& l) { return ! l.second.isMoving() && l.second.value() == 0.0; });
}

void ArrangementCanvas::setHovered (const ArrangementLayout::Hit& hit)
{
    const int clip = hit ? hit.block->clip : 0;
    if (clip == hoveredClip) return;
    if (hoveredClip != 0) lights[hoveredClip].fadeTo (0.0, motion::time::hoverOut);
    if (clip != 0)        lights[clip].fadeTo (1.0, motion::time::hoverIn);
    const int clipBefore = std::exchange (hoveredClip, clip), patternBefore = std::exchange (hoveredPattern, hit ? hit.block->pattern : 0);
    if (const auto* p = workspace.scene.pattern (hoveredPattern); p == nullptr || p->uses < 2) hoveredPattern = 0;

    // The two clips, and the others that play the same pattern as one of them.
    repaintBlocks ([&] (const Block& b)
    {
        return b.clip == clipBefore || b.clip == hoveredClip
                || (patternBefore != hoveredPattern && b.pattern != 0 && (b.pattern == patternBefore || b.pattern == hoveredPattern));
    });
}

/** At the lower edge of its clip, as far as that is in view. */
void ArrangementCanvas::placeOffer()
{
    const auto* clip = workspace.scene.clip (offer.clip());
    const auto* row = clip != nullptr ? layout.rowOf (clip->owner) : nullptr;
    const auto shown = row != nullptr ? juce::Rectangle<int>::leftTopRightBottom (state.axis.pixelAt (clip->start), row->y - state.top(), state.axis.pixelAt (clip->end()), row->bottom() - state.top()) : juce::Rectangle<int>();
    const bool isInView = shown.intersects (getLocalBounds());       // elsewhere it would seem to be about another clip
    offer.setVisible (isInView);
    if (! isInView) return;

    const int below = row->bottom() - state.top() + 2, above = row->y - state.top() - LinkOffer::height - 2;
    const juce::Rectangle<int> wanted (state.axis.pixelAt (clip->start) + 4, below + LinkOffer::height <= getHeight() ? below : above, offer.idealWidth(), LinkOffer::height);
    offer.setBounds (wanted.constrainedWithin (getLocalBounds()));
}

void ArrangementCanvas::mouseMove (const juce::MouseEvent& e)
{
    showWhatPressDoes (e.position, e.mods);
    if (lanes.setHovered (lanes.hitTest (e.getPosition()))) repaintLanes();
    if (isInLane (e.getPosition())) { setHovered ({}); return setMouseCursor (lanes.cursorAt (e.getPosition())); }

    const auto hit = layout.hitTest (toContent (e.getPosition()), state.axis);
    setHovered (hit);
    const auto tool = workspace.tool();
    const bool isOnTakes = hit.zone == Zone::takes || hit.zone == Zone::previousTake || hit.zone == Zone::nextTake;
    setMouseCursor (hit && tool != Tool::slice && hit.zone == Zone::gain ? juce::MouseCursor::UpDownResizeCursor
                    : hit && tool != Tool::slice && hit.zone != Zone::body && ! isOnTakes ? juce::MouseCursor::LeftRightResizeCursor
                    : ! hit && tool == Tool::draw ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
}

void ArrangementCanvas::mouseExit (const juce::MouseEvent&)
{
    if (timeline.current() != nullptr) return;
    setHovered ({});
    setBlade ({});
    setStamp ({});
    timeline.say ({}, {});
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
        if (onOpenClip) onOpenClip (hit.block->clip, state.axis.toTicks (e.position.x));
        return;
    }

    if (const auto place = stampAt (e.position, e.mods, true))
    {
        const auto added = makePaintDrag (*this, *place);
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
}
