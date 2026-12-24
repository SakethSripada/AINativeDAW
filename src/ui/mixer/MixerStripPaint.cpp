#include "MixerStrip.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
namespace
{
constexpr int roomForGlyph = 90;        // of a slot, for the glyph and the longer names beside it

/** Before the name of a device. */
juce::Rectangle<float> deviceLine (juce::Rectangle<int> slot)       { return slot.withWidth (2).translated (1, 0).reduced (0, 4).toFloat(); }
}

/** Repaints only the part of the bars between the old and the new level. */
void MixerStrip::showLevels()
{
    const auto& now = workspace.levels.track (channel);
    const auto area = meterArea();
    const int length = area.getHeight();
    showReductions();
    const Drawn next { meterPixels (now.left.level, length), meterPixels (now.left.peak, length), meterPixels (now.right.level, length), meterPixels (now.right.peak, length),
                       decibelText (now.highest), now.hasClipped };
    if (next == drawn) return;

    if (next.highest != drawn.highest) repaint (layout().peak);
    if (next.hasClipped != drawn.hasClipped) repaint (area.withTop (area.getY() - 8).withBottom (area.getY()));

    const auto [low, high] = std::minmax ({ next.left, next.leftPeak, next.right, next.rightPeak, drawn.left, drawn.leftPeak, drawn.right, drawn.rightPeak });
    const bool haveBarsMoved = std::tie (next.left, next.leftPeak, next.right, next.rightPeak) != std::tie (drawn.left, drawn.leftPeak, drawn.right, drawn.rightPeak);
    if (haveBarsMoved) repaint (area.withTop (area.getBottom() - high - 2).withBottom (area.getBottom() - low + 1));
    drawn = next;
}

void MixerStrip::paint (juce::Graphics& g)
{
    const auto l = layout();
    const auto* t = workspace.scene.track (channel);
    const auto plate = l.plate.toFloat();
    const bool isCurrent = workspace.selection.track() == channel, isSelected = isCurrent || workspace.selection.hasTrack (channel);

    const bool isPlate = isSelected || isMaster() || (t != nullptr && t->depth > 0);

    {
        // The ground shows only around a plate. What is left out keeps clear of the plate's edges,
        // which can lie between two pixels of the screen.
        const juce::Graphics::ScopedSaveState state (g);
        if (isPlate) g.excludeClipRegion (l.plate.reduced (2, (int) size::radiusGroup));
        g.fillAll (color::panel);
    }

    if (isSelected)                             drawRaised (g, plate, shade::strip, size::radiusGroup);
    else if (isMaster())                        drawRaised (g, plate, color::raised, size::radiusGroup);
    else if (isPlate)                           fillRounded (g, plate, color::grouped, size::radiusGroup);
    if (isCurrent) drawSelectRing (g, plate, size::radiusGroup);

    if (! l.addSlot.isEmpty() && g.clipRegionIntersects (l.slots.getUnion (l.addSlot).expanded (2, 4))) paintSlots (g, l);
    if (! isMaster() && ! l.addSend.isEmpty() && g.clipRegionIntersects (l.sends.getUnion (l.addSend).expanded (1, 3))) paintSends (g, l);
    if (g.clipRegionIntersects (l.fader.withRight (getWidth()))) paintFaderArea (g, l);
    paintName (g, l);
    paintText (g, l);

    if (t != nullptr && g.clipRegionIntersects (l.toggles))
    {
        const auto isOver = [&] (Part part) { return hovered.part == part || pressed.part == part; };
        const auto cell = [&] (Part part) { return toggleArea (part).reduced (0, 1); };
        const auto arm = cell (Part::arm);
        drawLetterGroup (g, cell (Part::solo).getUnion (arm.isEmpty() ? cell (Part::mute) : arm));
        if (! arm.isEmpty()) drawLetterToggle (g, arm, "R", workspace.recording.isArmed (channel), color::record, isOver (Part::arm), false);
        drawLetterToggle (g, cell (Part::mute), "M", t->mute, color::mute, isOver (Part::mute), t->isSilenced);
        drawLetterToggle (g, cell (Part::solo), "S", t->solo, color::solo, isOver (Part::solo), false);
    }
}

/** The name under a mark in the track's color. That of the current strip stands on a chip. */
void MixerStrip::paintName (juce::Graphics& g, const StripLayout& l)
{
    const auto* t = workspace.scene.track (channel);
    const auto color = t != nullptr ? t->color : color::on;
    const auto name = channelName();
    const auto fold = foldArea();
    const auto drawFold = [&] (juce::Colour c)
    {
        if (fold.isEmpty()) return;
        g.setColour (c);
        drawIcon (g, isGroupFolded() ? Icon::chevronRight : Icon::chevronLeft, fold.toFloat(), 11.0f);
    };

    if (workspace.selection.track() == channel)
    {
        const auto chip = l.plate.withTop (4).withHeight (20).reduced (isNarrow() ? 2 : 3, 0);
        drawRaised (g, chip.toFloat(), shade::of (color), size::radiusItem);
        drawFold (color::ink);
        g.setColour (color::ink);

        // The name stays where it is on other strips, condensed if need be. A longer one is
        // centered with as much space beside it as it can spare.
        auto face = chip.withTrimmedBottom (1).withRight (fold.isEmpty() ? chip.getRight() : fold.getX());
        const auto place = face.withLeft (l.name.getX()).withTrimmedRight (isNarrow() ? 2 : 5);
        if (textFits (name, TextStyle::strong, place.getWidth())) return drawText (g, name, TextStyle::strong, place);
        for (int space = 3; space > 0; --space)
            if (textFits (name, TextStyle::strong, face.getWidth() - 2 * space)) { face.reduce (space, 0); break; }
        return drawText (g, name, TextStyle::strong, face, juce::Justification::centred);
    }

    const bool isSilent = t != nullptr && (t->mute || t->isSilenced);
    drawPill (g, l.color.toFloat(), color.withAlpha (isSilent ? 0.5f : 1.0f));
    g.setColour (! isSilent ? color::text : workspace.selection.hasTrack (channel) ? color::text2 : color::text3);
    drawText (g, name, isNarrow() && ! fold.isEmpty() ? TextStyle::smallStrong : t == nullptr || t->isGroup ? TextStyle::strong : TextStyle::body, l.name.withTrimmedRight (fold.getWidth()));
    drawFold (hovered.part == Part::fold ? color::text : color::text2);
}

/** A place for something new, which only shows itself fully under the pointer. */
void MixerStrip::paintEmpty (juce::Graphics& g, juce::Rectangle<int> area, bool isOver)
{
    if (isOver) drawSunk (g, area.toFloat(), size::radiusControl);
    g.setColour (isOver ? color::text : color::emptyMark);
    drawIcon (g, Icon::plus, area.toFloat(), 10.0f);
}

/** Marks on both sides of the slot, with numbers beside the meter. A narrow strip has room for marks only behind the cap. */
void MixerStrip::paintScale (juce::Graphics& g, const StripLayout& l)
{
    const PixelGrid grid (g);
    const auto middle = fader.getBounds().toFloat().getCentreX(), reach = isNarrow() ? 9.0f : 14.0f;
    const auto numbers = juce::Rectangle<int> (0, 0, l.plate.getRight() - 3 - (meterArea().getRight() + 3), 9).withX (meterArea().getRight() + 3);

    for (int db : l.marks())
    {
        const auto y = std::round (l.yOf (db));
        const bool isMain = db == 0;
        g.setColour (isMain ? color::text3 : color::controlHover);
        const float length = db % 6 == 0 ? 5.0f : 3.0f;
        g.fillRect (grid.across (middle - reach, y, length));
        g.fillRect (grid.across (middle + reach - length, y, length));

        if (isNarrow() || isMaster() || db % 6 != 0) continue;
        g.setColour (isMain ? color::text2 : color::textOff);
        drawText (g, db > 0 ? "+" + juce::String (db) : juce::String (std::abs (db)), TextStyle::tiny, numbers.withY (juce::roundToInt (y) - 4));
    }
}

void MixerStrip::paintFaderArea (juce::Graphics& g, const StripLayout& l)
{
    // A fader that sets a send has the color of the return behind it.
    if (const auto* to = showsSendLevel() ? workspace.scene.track (group.sendOnFaders()) : nullptr; to != nullptr && channel != to->number)
        fillRounded (g, fader.getBounds().expanded (3, 0).toFloat(), to->color.withAlpha (0.22f), size::radiusControl);

    paintScale (g, l);
    const auto& levels = workspace.levels.track (channel);
    const auto area = meterArea();
    const int bar = (area.getWidth() - 1) / 2;
    drawMeterBar (g, area.withWidth (bar).toFloat(), levels.left.level, levels.left.peak, true);
    drawMeterBar (g, area.withLeft (area.getRight() - bar).toFloat(), levels.right.level, levels.right.peak, true);

    // The light that says it was too loud stays on until it is clicked.
    drawPill (g, area.withTop (area.getY() - 7).withHeight (5).toFloat(), levels.hasClipped ? color::record : color::deep);
}

void MixerStrip::paintText (juce::Graphics& g, const StripLayout& l)
{
    const auto* t = workspace.scene.track (channel);

    if (! l.pan.isEmpty() && t != nullptr && ! isNarrow())
    {
        g.setColour (color::text2);
        const int side = juce::roundToInt (std::abs (pan.getValue()));
        const auto beside = [&] (const Knob& knob) { return l.pan.withLeft (knob.getRight() + 3).withWidth (widthMode() == StripWidth::wide ? 21 : 40); };
        if (pan.isVisible())         drawText (g, side == 0 ? juce::String ("C") : (pan.getValue() < 0 ? "L" : "R") + juce::String (side), TextStyle::small, beside (pan));
        if (stereoWidth.isVisible()) drawText (g, juce::String (juce::roundToInt (t->width)) + (widthMode() == StripWidth::wide ? "" : "%"), TextStyle::small, beside (stereoWidth));
    }

    const auto align = isNarrow() ? juce::Justification::centred : juce::Justification::centredLeft;
    if (hovered.part == Part::level) drawSunk (g, l.level.expanded (3, 1).toFloat(), size::radiusItem);
    g.setColour (color::text);
    if (! showsSendLevel() || channel != group.sendOnFaders()) drawText (g, decibelText (fader.getValue()), TextStyle::small, l.level, align);

    const auto& levels = workspace.levels.track (channel);
    g.setColour (levels.highest > 0.0f ? color::meterHigh : levels.highest > -6.0f ? color::meterMid : color::text2);
    drawText (g, decibelText (levels.highest), TextStyle::small, l.peak, isNarrow() ? align : juce::Justification::centredRight);

    if (t != nullptr)
    {
        const auto* parent = workspace.scene.track (t->parent);
        g.setColour (hovered.part == Part::output ? color::text : color::text2);
        drawText (g, parent != nullptr ? parent->name : juce::String ("Master"), TextStyle::small, l.output, align);
    }
}
}
