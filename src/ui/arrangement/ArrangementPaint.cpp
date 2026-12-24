#include "ArrangementCanvas.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

/** What the timeline of the song looks like. */
namespace daw::ui
{
using Block = ArrangementLayout::Block;

void ArrangementCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    constexpr int section = 8;
    static const auto tint = color::canvas.overlaidWith (juce::Colours::white.withAlpha (0.02f));
    const auto& bars = workspace.scene.bars();
    const auto& axis = state.axis;
    const auto left = std::max<Ticks> (0, axis.toTicks (visible.getX() - 1));

    for (int bar = (bars.barAt (left) - 1) / (section * 2) * section * 2 + 1; axis.toX (bars.startOf (bar)) < visible.getRight(); bar += section * 2)
    {
        g.setColour (tint);
        g.fillRect (juce::Rectangle<int>::leftTopRightBottom (axis.pixelAt (bars.startOf (bar)), visible.getY(), axis.pixelAt (bars.startOf (bar + section)), visible.getBottom()));
    }

    const Ticks step = visibleGrid (state.step (workspace.scene.bar()), axis, workspace.scene.bar());

    for (Ticks t = bars.snapDown (left, step); ; t = bars.next (t, step))
    {
        const int x = axis.pixelAt (t);
        if (x > visible.getRight()) break;
        const int bar = bars.barAt (t);
        const bool isBar = bars.startOf (bar) == t;
        g.setColour (isBar && (bar - 1) % section == 0 ? color::lineSection : isBar ? color::lineBar : color::recess);
        g.fillRect (x, visible.getY(), 1, visible.getHeight());
    }
}

void ArrangementCanvas::paintRow (juce::Graphics& g, const ArrangementLayout::Row& row, juce::Rectangle<int> visible)
{
    const auto from = state.axis.toTicks (visible.getX() - 2), to = state.axis.toTicks (visible.getRight() + 2);

    if (row.track == workspace.selection.track())
    {
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.fillRect (visible.getX(), row.y - state.top(), visible.getWidth(), row.height);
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
            g.setColour (color::canvas);
            g.fillRect (area.withX (area.getX() - 1.0f).withWidth (1.0f));
        }

        painter.paint (g, workspace.scene, block, areaOf (row, block), state.axis, visible,
                       { block.type != Block::Type::summary && workspace.selection.hasClip (block.clip), block.clip == hoveredClip,
                         hoveredPattern != 0 && block.pattern == hoveredPattern && block.type == Block::Type::whole });
    }

    g.setColour (color::lineRow);
    g.fillRect (visible.getX(), row.bottom() - state.top() - 1, visible.getWidth(), 1);
}

void ArrangementCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (color::canvas);
    paintGrid (g, visible);

    for (auto& row : layout.rows())
    {
        if (row.bottom() - state.top() <= visible.getY()) continue;
        if (row.y - state.top() >= visible.getBottom()) break;
        paintRow (g, row, visible);
    }

    paintNewClip (g);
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

    if (dropLine)
    {
        g.setColour (color::select);
        g.fillRect (state.axis.pixelAt (*dropLine) - 1, visible.getY(), 3, visible.getHeight());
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

    juce::Path outline, dashes;
    outline.addRoundedRectangle (area->reduced (0.5f), size::radiusItem);
    const float pattern[] { 5.0f, 4.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashes, outline, pattern, 2);
    g.setColour (t->color.withAlpha (0.08f));
    g.fillPath (outline);
    g.setColour (t->color.withAlpha (0.8f));
    g.fillPath (dashes);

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
