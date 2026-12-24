#include "ArrangementCanvas.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

/** What the timeline of the song looks like. */
namespace daw::ui
{
using Block = ArrangementLayout::Block;

namespace
{
/** The outline of a clip that isn't there yet. */
void drawDashed (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Path outline, dashed;
    outline.addRoundedRectangle (area.reduced (0.5f), size::radiusItem);
    const float dashes[] { 4.0f, 3.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.fillPath (dashed);
}
}

void ArrangementCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    constexpr int section = 8;
    static const auto tint = color::canvas.overlaidWith (juce::Colours::white.withAlpha (0.02f));
    const auto& bars = workspace.scene.bars();
    const auto& axis = state.axis;
    const PixelGrid pixels (g);
    const auto left = std::max<Ticks> (0, axis.toTicks (visible.getX() - 1));

    for (int bar = (bars.barAt (left) - 1) / (section * 2) * section * 2 + 1; axis.toX (bars.startOf (bar)) < visible.getRight(); bar += section * 2)
    {
        g.setColour (tint);
        g.fillRect (pixels.snapped (juce::Rectangle<int>::leftTopRightBottom (axis.pixelAt (bars.startOf (bar)), visible.getY(), axis.pixelAt (bars.startOf (bar + section)), visible.getBottom()).getIntersection (visible).toFloat()));
    }

    const Ticks step = visibleGrid (state.step (workspace.scene.bar()), axis, workspace.scene.bar());

    for (Ticks t = bars.snapDown (left, step); ; t = bars.next (t, step))
    {
        const int x = axis.pixelAt (t);
        if (x >= visible.getRight()) break;
        if (x < visible.getX()) continue;
        const int bar = bars.barAt (t);
        const bool isBar = bars.startOf (bar) == t;
        g.setColour (isBar && (bar - 1) % section == 0 ? color::lineSection : isBar ? color::lineBar : color::recess);
        g.fillRect (pixels.down ((float) x, (float) visible.getY(), (float) visible.getHeight()));
    }
}

/** The canvas and its grid, but not where wide clips lie over them, which would double the pixels to fill. */
void ArrangementCanvas::paintGround (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    constexpr int narrowest = 32, corner = (int) size::radiusItem + 1;

    const PixelGrid pixels (g);
    const auto paintPart = [&] (juce::Rectangle<int> part)
    {
        if (part = part.getIntersection (visible); part.isEmpty()) return;
        g.setColour (color::canvas);
        g.fillRect (pixels.snapped (part.toFloat()));
        paintGrid (g, part);
    };

    if (layout.isMoving()) return paintPart (visible);
    int y = visible.getY();
    const auto from = state.axis.toTicks (visible.getX()), to = state.axis.toTicks (visible.getRight());

    for (auto& row : layout.rows())
    {
        const int rowTop = row.y - state.top(), rowBottom = row.bottom() - state.top();
        if (rowBottom <= y) continue;
        if (rowTop >= visible.getBottom()) break;
        int x = visible.getX(), top = rowTop, bottom = rowTop;

        for (auto& block : layout.blocks (layout.indexOf (row)))
        {
            if (block.start >= to) break;
            if (block.end <= from || block.slots > 1.0f || block.type == Block::Type::summary || motion.find (block) != nullptr || isCarriedAway (block)) continue;
            const auto area = areaOf (row, block).getSmallestIntegerContainer();
            if (area.getWidth() < narrowest) continue;

            if (bottom == top)      // all of them are equally high
            {
                top = area.getY();
                bottom = area.getBottom();
                paintPart ({ visible.getX(), y, visible.getWidth(), top - y });
            }

            paintPart (juce::Rectangle<int>::leftTopRightBottom (x, top, area.getX() + corner, bottom));
            x = juce::jmax (x, area.getRight() - corner);
        }

        if (bottom == top) continue;
        paintPart (juce::Rectangle<int>::leftTopRightBottom (x, top, juce::jmax (x, visible.getRight()), bottom));
        y = bottom;
    }

    paintPart ({ visible.getX(), y, visible.getWidth(), visible.getBottom() - y });
}

void ArrangementCanvas::paintRow (juce::Graphics& g, const ArrangementLayout::Row& row, juce::Rectangle<int> visible)
{
    const auto from = state.axis.toTicks (visible.getX() - 2), to = state.axis.toTicks (visible.getRight() + 2);

    if (const auto* current = layout.rowShowing (workspace.selection.track()); current != nullptr && current->track == row.track)
    {
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.fillRect (visible.getX(), row.y - state.top(), visible.getWidth(), row.height);
    }

    Ticks lastEnd = 0;
    for (auto& block : layout.blocks (layout.indexOf (row)))
    {
        if (std::min (block.start, block.takesIn.start) >= to) continue;
        const bool isOverlapping = block.slots <= 1.0f && block.start < lastEnd;
        lastEnd = std::max (lastEnd, block.end);
        if (std::max (block.end, block.takesIn.end) <= from || motion.find (block) != nullptr || isCarriedAway (block)) continue;

        // What is repainted can be the places of a few clips with many others between them.
        const auto area = areaOf (row, block);
        auto painted = area.getSmallestIntegerContainer().expanded (4);
        if (const auto control = ArrangementLayout::takeControl (block, state.axis)) painted = painted.getUnion (painted.withX ((int) control->first).withRight ((int) control->second + 1));
        if (! g.clipRegionIntersects (painted)) continue;

        if (isOverlapping)      // no grid line shows between the two, so one is drawn
        {
            g.setColour (color::canvas);
            g.fillRect (area.withX (area.getX() - 1.0f).withWidth (1.0f));
        }

        painter.paint (g, workspace.scene, block, area, state.axis, visible, styleOf (block));
    }

    if (! workspace.scene.isHeard (row.track))
    {
        g.setColour (color::canvas.withAlpha (1.0f - unheard));
        g.fillRect (visible.getX(), row.y - state.top(), visible.getWidth(), row.height - 1);
    }

    g.setColour (color::lineRow);
    g.fillRect (visible.getX(), row.bottom() - state.top() - 1, visible.getWidth(), 1);
}

ClipPainter::Style ArrangementCanvas::styleOf (const Block& block) const
{
    const auto light = lights.find (block.clip);
    return { block.type != Block::Type::summary && workspace.selection.hasClip (block.clip), block.clip == hoveredClip,
             hoveredPattern != 0 && block.pattern == hoveredPattern && block.type == Block::Type::whole,
             light != lights.end() ? (float) light->second.value() : 0.0f };
}

/** Rows on their way slide over the ones that stay, and one that is held lies on top of all. */
void ArrangementCanvas::paintRows (juce::Graphics& g, juce::Rectangle<int> visible)
{
    const auto inView = [&] (const ArrangementLayout::Row& row) { return row.bottom() - state.top() > visible.getY() && row.y - state.top() < visible.getBottom(); };
    if (! layout.isMoving())
    {
        for (auto& row : layout.rows()) if (inView (row)) paintRow (g, row, visible);
        return;
    }

    const auto paintOver = [&] (const ArrangementLayout::Row& row)
    {
        if (! inView (row)) return;
        const juce::Graphics::ScopedSaveState saved (g);
        const juce::Rectangle<int> area (0, row.y - state.top(), getWidth(), row.height);
        if (! g.reduceClipRegion (area)) return;
        g.fillAll (layout.isLifted (row.track) ? color::recess : color::canvas);
        paintGrid (g, visible);
        paintRow (g, row, visible);
    };

    for (auto& row : layout.rows()) if (! layout.isGliding (row.track) && ! layout.isLifted (row.track) && inView (row)) paintRow (g, row, visible);
    for (auto& row : layout.rows()) if (layout.isGliding (row.track) && ! layout.isLifted (row.track)) paintOver (row);
    for (auto& row : layout.rows()) if (layout.isLifted (row.track)) paintOver (row);
}

/** Clips on their way, those that leave first and the selected ones over all others. */
void ArrangementCanvas::paintMoving (juce::Graphics& g, juce::Rectangle<int> visible)
{
    const auto paintAll = [&] (auto&& isWanted)
    {
        for (auto& [key, m] : motion.all())
        {
            const auto area = m.area (state.axis, state.top()).toFloat();
            if (! isWanted (m) || ! area.intersects (visible.toFloat())) continue;
            const auto [block, off] = m.shown();
            auto axis = state.axis;
            axis.origin -= off;
            painter.paint (g, workspace.scene, block, area, axis, visible, styleOf (block));

            const float light = (float) m.presence.value() * (workspace.scene.isHeard (m.block.colorOf) ? 1.0f : unheard);
            if (light < 1.0f)
            {
                g.setColour (color::canvas.withAlpha (1.0f - light));
                g.fillRect (area);
            }
        }
    };

    const auto isSelected = [this] (auto& m) { return workspace.selection.hasClip (m.block.clip); };
    paintAll ([] (auto& m) { return m.isLeaving; });
    paintAll ([&] (auto& m) { return ! m.isLeaving && ! isSelected (m); });
    paintAll ([&] (auto& m) { return ! m.isLeaving && isSelected (m); });
}

/** A light line with a dark one on both sides, to be seen on every color. */
void ArrangementCanvas::paintBlade (juce::Graphics& g) const
{
    const juce::Rectangle<int> line (state.axis.pixelAt (blade->at), blade->top - state.top(), 1, blade->bottom - blade->top);
    g.setColour (color::ink);
    g.fillRect (line.expanded (1, 0));
    g.setColour (color::select);
    g.fillRect (line);
}

void ArrangementCanvas::paintStamp (juce::Graphics& g, juce::Rectangle<int> visible)
{
    const auto area = areaOf (*stamp);
    if (! area.intersects (visible.toFloat())) return;
    const auto& blocks = layout.blocks (layout.indexOf (*layout.rowOf (stamp->track)));

    if (const auto source = std::find_if (blocks.begin(), blocks.end(), [&] (auto& b) { return b.clip == stamp->source; }); source != blocks.end())
    {
        // The clip itself, seen from where it would be.
        auto axis = state.axis;
        axis.origin -= (double) (stamp->start - source->start);
        painter.paint (g, workspace.scene, *source, area, axis, visible, {});
        g.setColour (color::canvas.withAlpha (0.55f));
        g.fillRect (area);
    }

    g.setColour (color::text2);
    drawDashed (g, area);
}

void ArrangementCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    painter.begin (state.axis);
    paintGround (g, visible);
    paintRows (g, visible);

    paintNewClip (g);
    if (! motion.isEmpty()) paintMoving (g, visible);
    if (carried) paintCarried (g, visible);
    if (stamp) paintStamp (g, visible);
    if (blade) paintBlade (g);
    lanes.paint (g, visible);
    paintMarks (g);
    if (workspace.recording.isRecording()) paintRecording (g);
    if (workspace.scene.clipList().empty() && workspace.marks().clips.empty()) paintEmptyState (g);

    if (! marquee.isEmpty())
    {
        const auto area = marquee.translated (0, -state.top()).toFloat();
        g.setColour (color::select.withAlpha (0.08f));
        g.fillRect (area);
        g.setColour (color::select.withAlpha (0.8f));
        g.drawRect (area, 1.0f);
    }

    if (playheadX >= visible.getX() - playheadGlow - 1 && playheadX <= visible.getRight() + playheadGlow)
    {
        g.setColour (color::select.withAlpha (0.045f));
        g.fillRect (playheadX - playheadGlow, 0, 2 * playheadGlow + 1, getHeight());
        g.setColour (color::select);
        g.fillRect ((float) playheadX, 0.0f, 1.5f, (float) getHeight());
    }
}

std::optional<juce::Rectangle<float>> ArrangementCanvas::newClipArea() const
{
    const auto& made = workspace.target().added;
    const auto* row = made ? layout.rowOf (made->track) : nullptr;
    if (row == nullptr) return {};
    Block block;
    block.start = made->start;
    block.end = made->end();
    return areaOf (*row, block);
}

/** Dashed, because the first note is what makes it. */
void ArrangementCanvas::paintNewClip (juce::Graphics& g) const
{
    const auto area = newClipArea();
    const auto* t = area ? workspace.scene.track (workspace.target().added->track) : nullptr;
    if (t == nullptr || ! area->intersects (g.getClipBounds().toFloat())) return;

    fillRounded (g, *area, t->color.withAlpha (0.08f), size::radiusItem);
    g.setColour (t->color.withAlpha (0.8f));
    drawDashed (g, *area);

    g.setColour (color::text2);
    if (area->getWidth() > 60.0f) drawText (g, "New clip. The first note makes it", TextStyle::small, area->getSmallestIntegerContainer().reduced (8, 3).withHeight (14));
}

/** What has been recorded so far. */
void ArrangementCanvas::paintRecording (juce::Graphics& g) const
{
    const auto left = (float) state.axis.toX (workspace.recording.start());
    if ((float) playheadX <= left) return;

    for (auto& row : layout.rows())
    {
        if (! workspace.recording.isArmed (row.track)) continue;
        const auto area = juce::Rectangle<float>::leftTopRightBottom (std::round (left) + 1.0f, (float) (row.y - state.top()) + 2.0f, (float) playheadX, (float) (row.bottom() - state.top()) - 3.0f);
        const auto& colors = TrackColors::of (color::record);
        drawClip (g, area, colors.base, colors.body, area.getHeight() >= (float) clipHeightForBody ? clipBandHeight : (int) area.getHeight());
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

        if (isNew)                          fillRounded (g, *area, color::proposalDim.withAlpha (0.85f), size::radiusItem);
        else if (m.type == Type::removed)   fillRounded (g, *area, color::canvas.withAlpha (0.6f), size::radiusItem);
        if (isNew || m.type == Type::removed) drawHatching (g, *area, (isNew ? color::proposal : color::text2).withAlpha (0.25f));
        drawMarkOutline (g, *area, m.type, m.isChosen, size::radiusItem);

        // The clip's own name would be half under the tab, so it is covered and written beside it.
        const auto nameArea = area->toNearestInt().withHeight (clipBandHeight).withTrimmedLeft (15).withTrimmedRight (2);
        const float nameWidth = juce::jmin ((float) nameArea.getWidth(), textWidth (m.name, TextStyle::smallStrong));
        const bool showsName = nameArea.getWidth() >= 8;

        if (showsName && ! isNew)
        {
            const auto* owner = workspace.scene.track (m.shown().owner);
            g.setColour (m.type == Type::removed ? color::raised : owner != nullptr ? owner->color : color::mutedClip);
            g.fillRect (nameArea.withTrimmedTop (2).toFloat().withLeft (area->getX() + markTabSize - size::radiusItem).withRight ((float) nameArea.getX() + nameWidth + 4.0f));
        }

        if (showsName)
        {
            g.setColour (isNew ? color::text : m.type == Type::removed ? color::text2 : color::ink);
            drawText (g, m.name, TextStyle::smallStrong, nameArea);
            if (m.type == Type::removed) g.fillRect ((float) nameArea.getX(), (float) nameArea.getCentreY(), nameWidth, 1.0f);
        }

        // Over the cover, which would show in the round corner of the tab.
        if (area->getWidth() > markTabSize + 3.0f) drawMarkTab (g, *area, m.type);
        if (workspace.selection.hasClip (m.shown().number)) drawSolidRing (g, *area, size::radiusItem);
    }
}

/** Unless the clip that the editors offer says what to do. */
void ArrangementCanvas::paintEmptyState (juce::Graphics& g) const
{
    if (newClipArea()) return;
    const auto& rows = layout.rows();
    g.setColour (color::text2);
    drawText (g, rows.empty() ? "Drag sounds here, or add a track" : "Drag sounds here, or double-click a lane to add a clip", TextStyle::body,
              juce::Rectangle<int> (12, rows.empty() ? 0 : rows.front().y - state.top(), 400, 44));
}
}
