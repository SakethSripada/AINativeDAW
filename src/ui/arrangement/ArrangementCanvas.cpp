#include "ArrangementCanvas.h"
#include "commands/PatternCommands.h"
#include "ui/arrangement/ArrangementDrags.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
using Block = ArrangementLayout::Block;
using Zone = ArrangementLayout::Zone;

namespace
{
constexpr int playheadGlow = 3;         // pixels on each side of the line
}

ArrangementCanvas::ArrangementCanvas (Workspace& w, ArrangementState& s, ArrangementLayout& l, const LaneValues& values)
    : workspace (w), state (s), layout (l), lanes (*this, values)
{
    setOpaque (true);
    setTitle ("Timeline");
    painter.waveforms.onLoaded = [this] { repaint(); };
    workspace.clock.add (*this);
}

ArrangementCanvas::~ArrangementCanvas()     { workspace.clock.remove (*this); }

Ticks ArrangementCanvas::grid (juce::ModifierKeys mods) const                   { return mods.isAltDown() ? 0 : state.grid; }
Ticks ArrangementCanvas::snapped (Ticks t, juce::ModifierKeys mods) const       { return std::max<Ticks> (0, workspace.scene.bars().snap (t, grid (mods))); }

//==============================================================================
juce::Rectangle<float> ArrangementCanvas::areaOf (const ArrangementLayout::Row& row, const Block& block) const
{
    // Whole pixels: a soft edge on every clip costs time and looks blurred. The pixel between
    // two clips is the one of the grid line.
    const auto left = (float) std::round (state.axis.toX (block.start)) + 1.0f, right = (float) std::round (state.axis.toX (block.end));
    const auto area = juce::Rectangle<float>::leftTopRightBottom (left, (float) (row.y - state.scrollY) + 2.0f,
                                                                  juce::jmax (left + 1.0f, right), (float) (row.bottom() - state.scrollY) - 3.0f);

    if (block.type == Block::Type::summary)
    {
        const auto step = area.getHeight() / block.slots;
        const auto top = std::round (area.getY() + step * block.slot);
        return area.withTop (top).withHeight (juce::jmax (1.0f, std::round (step) - 1.0f));
    }

    return area;
}

void ArrangementCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    constexpr int section = 8;
    const auto& bars = workspace.scene.bars();
    const auto& axis = state.axis;
    const auto left = std::max<Ticks> (0, axis.toTicks (visible.getX() - 1));

    for (int bar = (bars.barAt (left) - 1) / (section * 2) * section * 2 + 1; axis.toX (bars.startOf (bar)) < visible.getRight(); bar += section * 2)
    {
        g.setColour (juce::Colours::white.withAlpha (0.02f));
        g.fillRect (juce::Rectangle<int>::leftTopRightBottom (juce::roundToInt (axis.toX (bars.startOf (bar))), visible.getY(), juce::roundToInt (axis.toX (bars.startOf (bar + section))), visible.getBottom()));
    }

    const Ticks step = visibleGrid (state.grid, axis, workspace.scene.bar());

    for (Ticks t = bars.snapDown (left, step); ; t = bars.next (t, step))
    {
        const int x = juce::roundToInt (axis.toX (t));
        if (x > visible.getRight()) break;
        const int bar = bars.barAt (t);
        const bool isBar = bars.startOf (bar) == t;
        g.setColour (isBar && (bar - 1) % section == 0 ? colour::lineSection : isBar ? colour::lineBar : colour::recess);
        g.fillRect (x, visible.getY(), 1, visible.getHeight());
    }
}

void ArrangementCanvas::paintRow (juce::Graphics& g, const ArrangementLayout::Row& row, juce::Rectangle<int> visible)
{
    const auto from = state.axis.toTicks (visible.getX() - 2), to = state.axis.toTicks (visible.getRight() + 2);

    if (row.track == workspace.selection.track())
    {
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.fillRect (visible.getX(), row.y - state.scrollY, visible.getWidth(), row.height);
    }

    Ticks lastEnd = 0;
    for (auto& block : layout.blocks (layout.indexOf (row)))
    {
        if (block.start >= to) break;
        const bool isOverlapping = block.type != Block::Type::summary && block.start < lastEnd;
        lastEnd = std::max (lastEnd, block.end);
        if (block.end <= from) continue;

        if (isOverlapping)      // no grid line shows between the two, so one is drawn
        {
            const auto area = areaOf (row, block);
            g.setColour (colour::canvas);
            g.fillRect (area.withX (area.getX() - 1.0f).withWidth (1.0f));
        }

        painter.paint (g, workspace.scene, block, areaOf (row, block), state.axis, visible,
                       { block.type != Block::Type::summary && workspace.selection.hasClip (block.clip), block.clip == hoveredClip,
                         hoveredPattern != 0 && block.pattern == hoveredPattern && block.type == Block::Type::whole });
    }

    g.setColour (colour::lineRow);
    g.fillRect (visible.getX(), row.bottom() - state.scrollY - 1, visible.getWidth(), 1);
}

void ArrangementCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::canvas);
    paintGrid (g, visible);

    for (auto& row : layout.rows())
    {
        if (row.bottom() - state.scrollY <= visible.getY()) continue;
        if (row.y - state.scrollY >= visible.getBottom()) break;
        paintRow (g, row, visible);
    }

    lanes.paint (g, visible);
    paintMarks (g);
    if (workspace.recording.isRecording()) paintRecording (g);
    if (workspace.scene.clipList().empty() && workspace.marks().clips.empty()) paintEmptyState (g);

    if (! marquee.isEmpty())
    {
        const auto area = marquee.translated (0, -state.scrollY).toFloat();
        g.setColour (colour::select.withAlpha (0.08f));
        g.fillRect (area);
        g.setColour (colour::select.withAlpha (0.8f));
        g.drawRect (area, 1.0f);
    }

    if (dropLine)
    {
        g.setColour (colour::select);
        g.fillRect (juce::roundToInt (state.axis.toX (*dropLine)) - 1, visible.getY(), 3, visible.getHeight());
    }

    if (playheadX >= visible.getX() - playheadGlow - 1 && playheadX <= visible.getRight() + playheadGlow)
    {
        g.setColour (colour::select.withAlpha (0.045f));
        g.fillRect (playheadX - playheadGlow, 0, 2 * playheadGlow + 1, getHeight());
        g.setColour (colour::select);
        g.fillRect ((float) playheadX, 0.0f, 1.5f, (float) getHeight());
    }
}

/** What has been recorded so far. */
void ArrangementCanvas::paintRecording (juce::Graphics& g) const
{
    const auto left = (float) state.axis.toX (workspace.recording.start());
    if ((float) playheadX <= left) return;

    for (auto& row : layout.rows())
    {
        if (! workspace.recording.isArmed (row.track)) continue;
        const auto area = juce::Rectangle<float>::leftTopRightBottom (std::round (left) + 1.0f, (float) (row.y - state.scrollY) + 2.0f, (float) playheadX, (float) (row.bottom() - state.scrollY) - 3.0f);
        const auto& colours = TrackColours::of (colour::record);
        drawClip (g, area, colours.base, colours.body, area.getHeight() >= (float) clipHeightForBody ? clipBandHeight : (int) area.getHeight());
    }
}

/** Proposed changes, on the row of the track or group that owns the clip. */
void ArrangementCanvas::paintMarks (juce::Graphics& g) const
{
    using Type = Marks::Type;

    const auto areaFor = [&] (const ClipItem& clip) -> std::optional<juce::Rectangle<float>>
    {
        const auto* row = layout.rowOf (clip.owner);
        if (row == nullptr) return {};
        Block block;
        block.start = clip.start;
        block.end = clip.end();
        const auto area = areaOf (*row, block);
        return area.intersects (g.getClipBounds().toFloat()) ? std::optional (area) : std::nullopt;
    };

    for (auto& m : workspace.marks().clips)
    {
        // Where it was, for a clip that moves.
        if (m.hasMoved())
            if (const auto old = areaFor (m.before)) drawMarkOutline (g, *old, Type::removed, m.isChosen, size::radiusItem);

        const auto area = areaFor (m.shown());
        if (! area) continue;
        const bool isNew = m.type == Type::added || m.hasMoved();

        if (isNew)                          fillRounded (g, *area, colour::proposalDim.withAlpha (0.85f), size::radiusItem);
        else if (m.type == Type::removed)   fillRounded (g, *area, colour::canvas.withAlpha (0.6f), size::radiusItem);
        if (isNew || m.type == Type::removed) drawHatching (g, *area, (isNew ? colour::proposal : colour::text2).withAlpha (0.25f));
        drawMarkOutline (g, *area, m.type, m.isChosen, size::radiusItem);

        // The clip's own name would be half under the tab, so it is covered and written beside it.
        const auto nameArea = area->toNearestInt().withHeight (clipBandHeight).withTrimmedLeft (15).withTrimmedRight (2);
        const float nameWidth = juce::jmin ((float) nameArea.getWidth(), textWidth (m.name, TextStyle::smallStrong));
        const bool showsName = nameArea.getWidth() >= 8;

        if (showsName && ! isNew)
        {
            const auto* owner = workspace.scene.track (m.shown().owner);
            g.setColour (m.type == Type::removed ? colour::raised : owner != nullptr ? owner->colour : colour::mutedClip);
            g.fillRect (nameArea.withTrimmedTop (2).toFloat().withLeft (area->getX() + markTabSize - size::radiusItem).withRight ((float) nameArea.getX() + nameWidth + 4.0f));
        }

        if (showsName)
        {
            g.setColour (isNew ? colour::text : m.type == Type::removed ? colour::text2 : colour::ink);
            drawText (g, m.name, TextStyle::smallStrong, nameArea);
            if (m.type == Type::removed) g.fillRect ((float) nameArea.getX(), (float) nameArea.getCentreY(), nameWidth, 1.0f);
        }

        // Over the cover, which would show in the round corner of the tab.
        if (area->getWidth() > markTabSize + 3.0f) drawMarkTab (g, *area, m.type);
        if (workspace.selection.hasClip (m.shown().number)) drawSolidRing (g, *area, size::radiusItem);
    }
}

void ArrangementCanvas::paintEmptyState (juce::Graphics& g) const
{
    const auto& rows = layout.rows();
    const int y = rows.empty() ? 0 : rows.front().y - state.scrollY;
    const auto ghost = juce::Rectangle<int> (juce::roundToInt (state.axis.toX (0)), y + 1, juce::roundToInt (state.axis.pixels (workspace.scene.bar() * 4)), 42).toFloat();

    if (! rows.empty())
    {
        juce::Path outline, dashed;
        outline.addRoundedRectangle (ghost.reduced (0.5f), size::radiusItem);
        const float dashes[] { 4.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (colour::textOff);
        g.fillPath (dashed);
    }

    g.setColour (colour::text2);
    drawText (g, rows.empty() ? "Drag sounds here, or add a track" : "Drag sounds here, or double-click a lane to add a clip", TextStyle::body,
              juce::Rectangle<int> (juce::jmax (12, (int) ghost.getRight() + 12), y, 300, 44));
}

//==============================================================================
void ArrangementCanvas::frame (double)
{
    const bool isPlaying = workspace.transport.isPlaying();
    const bool hasStopped = wasPlaying && ! isPlaying;
    if (isPlaying && ! wasPlaying) isFollowing = true;
    wasPlaying = isPlaying;

    int x = juce::roundToInt (state.axis.toX (workspace.transport.position()));

    // Turns the page when the playhead leaves it, until the user scrolls away, and goes back
    // with it when playing stops.
    if ((isPlaying || hasStopped) && isFollowing && drag == nullptr && (x > getWidth() - 4 || x < 0))
    {
        state.axis.origin = juce::jmax (0.0, (double) workspace.transport.position() - 24.0 * state.axis.ticksPerPixel);
        x = juce::roundToInt (state.axis.toX (workspace.transport.position()));
        if (onViewMoved) onViewMoved();
    }

    if (const bool isRecording = workspace.recording.isRecording(); std::exchange (wasRecording, isRecording) != isRecording) repaint();
    if (x == playheadX) return;

    // While recording, everything between the two places has to be filled in, and what was the
    // rounded end before.
    if (wasRecording) repaint (juce::jmin (x, playheadX) - 12, 0, std::abs (x - playheadX) + 14, getHeight());
    const auto repaintPlayhead = [this] { repaint (playheadX - playheadGlow, 0, 2 * playheadGlow + 1, getHeight()); };
    repaintPlayhead();
    playheadX = x;
    repaintPlayhead();
}

void ArrangementCanvas::setMarquee (juce::Rectangle<int> area)
{
    if (area == marquee) return;
    repaint (marquee.translated (0, -state.scrollY).expanded (2));
    marquee = area;
    repaint (marquee.translated (0, -state.scrollY).expanded (2));
}

//==============================================================================
void ArrangementCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (drag != nullptr) return;        // another button during a drag

    if (e.mods.isPopupMenu() && ! isInLane (e.getPosition()) && workspace.tool() != Tool::draw)
    {
        const auto hit = layout.hitTest (toContent (e.getPosition()), state.axis);
        if (! hit) return;
        if (! workspace.selection.hasClip (hit.block->clip)) workspace.selection.selectClip (hit.block->clip, layout.rowAt (toContent (e.getPosition()).y)->track, hit.block->pattern);
        if (onClipMenu) onClipMenu (hit.block->clip, state.axis.toTicks (e.x));
        return;
    }

    drag = beginDrag (e);
    if (drag == nullptr) return;
    drag->move (e);
    setMouseCursor (drag->cursor());
    beginDragAutoRepeat (30);           // so that a drag past the edge keeps scrolling
}

std::unique_ptr<CanvasDrag> ArrangementCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown()) return makePanDrag (*this);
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

void ArrangementCanvas::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == nullptr) return;
    const double beyond = e.x < 0 ? e.x : e.x > getWidth() ? e.x - getWidth() : 0.0;

    if (beyond != 0.0 && isRealDrag (e) && ! e.mods.isMiddleButtonDown())
    {
        state.axis.scrollBy (juce::jlimit (-24.0, 24.0, beyond / 2.0));
        if (onViewMoved) onViewMoved();
    }

    drag->move (e);
}

void ArrangementCanvas::mouseUp (const juce::MouseEvent& e)
{
    if (auto finished = std::move (drag)) finished->finish();
    mouseMove (e);
}

bool ArrangementCanvas::cancelDrag()
{
    if (drag == nullptr) return false;
    drag.reset();
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

void ArrangementCanvas::setHovered (const ArrangementLayout::Hit& hit)
{
    const int clip = hit ? hit.block->clip : 0;
    if (clip == hoveredClip) return;
    hoveredClip = clip;
    hoveredPattern = hit ? hit.block->pattern : 0;
    if (const auto* p = workspace.scene.pattern (hoveredPattern); p == nullptr || p->uses < 2) hoveredPattern = 0;
    repaint();
}

void ArrangementCanvas::mouseMove (const juce::MouseEvent& e)
{
    if (lanes.setHovered (lanes.hitTest (e.getPosition()))) repaint();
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
    if (drag != nullptr) return;
    setHovered ({});
    if (lanes.setHovered ({})) repaint();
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
        const auto* owner = pattern != nullptr ? workspace.scene.track (pattern->owner) : nullptr;
        if (workspace.onOpenEditor) workspace.onOpenEditor (owner != nullptr && owner->isGroup ? Editor::steps : Editor::notes);
        return;
    }

    if (auto added = makeDrawDrag (*this, row->track, state.axis.toTicks (e.x), false))
    {
        added->move (e);
        added->finish();
    }
}

//==============================================================================
bool scrollOrZoom (ArrangementState& state, const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const double direction = wheel.isReversed ? -1.0 : 1.0;
    const double dx = wheel.deltaX * direction, dy = wheel.deltaY * direction;

    if (e.mods.isCommandDown() && e.mods.isShiftDown()) return false;       // zooms the height, which the view does
    if (e.mods.isCommandDown())     state.axis.zoomAround (e.position.x, std::pow (1.8, dy != 0.0 ? dy : dx), ArrangementState::finest, ArrangementState::coarsest);
    else if (e.mods.isShiftDown())  state.axis.scrollBy (-(dy != 0.0 ? dy : dx) * 240.0);
    else
    {
        state.scrollY -= juce::roundToInt (dy * 200.0);
        state.axis.scrollBy (-dx * 240.0);
    }

    return true;
}

void ArrangementCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! scrollOrZoom (state, e, wheel)) return juce::Component::mouseWheelMove (e, wheel);
    isFollowing = false;
    if (onViewMoved) onViewMoved();
}

void ArrangementCanvas::mouseMagnify (const juce::MouseEvent& e, float factor)
{
    state.axis.zoomAround (e.position.x, factor, ArrangementState::finest, ArrangementState::coarsest);
    if (onViewMoved) onViewMoved();
}

//==============================================================================
Hint ArrangementCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
    if (drag != nullptr) return { drag->describe(), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };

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
