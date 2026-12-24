#include "MixerStrip.h"
#include "ui/devices/DeviceActions.h"
#include "ui/theme/DeviceLook.h"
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
    const Drawn next { meterPixels (now.left.level, length), meterPixels (now.left.peak, length), meterPixels (now.right.level, length), meterPixels (now.right.peak, length),
                       decibelText (now.highest), now.hasClipped };
    if (next == drawn) return;

    if (next.highest != drawn.highest) repaint (layout().peak);
    if (next.hasClipped != drawn.hasClipped) repaint (area.withTop (layout().fader.getY()).withBottom (area.getY()));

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

    if (g.clipRegionIntersects (l.slots.expanded (2, 4))) paintSlots (g, l);
    if (! isMaster() && ! l.sends.isEmpty() && g.clipRegionIntersects (l.sends.expanded (1))) paintSends (g, l);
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

    if (workspace.selection.track() == channel)
    {
        const auto chip = l.plate.withTop (4).withHeight (20).reduced (widthMode == StripWidth::narrow ? 2 : 3, 0);
        drawRaised (g, chip.toFloat(), shade::of (color), size::radiusItem);
        g.setColour (color::ink);

        // The name stays where it is on other strips, condensed if need be. A longer one is
        // centered with as much space beside it as it can spare.
        auto face = chip.withTrimmedBottom (1);
        const auto place = face.withLeft (l.name.getX()).withTrimmedRight (widthMode == StripWidth::narrow ? 2 : 5);
        if (textFits (name, TextStyle::strong, place.getWidth())) return drawText (g, name, TextStyle::strong, place);
        for (int space = 3; space > 0; --space)
            if (textFits (name, TextStyle::strong, face.getWidth() - 2 * space)) { face.reduce (space, 0); break; }
        return drawText (g, name, TextStyle::strong, face, juce::Justification::centred);
    }

    const bool isSilent = t != nullptr && (t->mute || t->isSilenced);
    drawPill (g, l.color.toFloat(), color.withAlpha (isSilent ? 0.5f : 1.0f));
    g.setColour (! isSilent ? color::text : workspace.selection.hasTrack (channel) ? color::text2 : color::text3);
    drawText (g, name, t == nullptr || t->isGroup ? TextStyle::strong : TextStyle::body, l.name);
}

/** The devices of a strip are one plate with grooves between them. Below it is a quiet plus. */
void MixerStrip::paintSlots (juce::Graphics& g, const StripLayout& l)
{
    const auto& list = devices();
    const int count = (int) list.size(), shown = juce::jlimit (0, l.visibleSlots, count - firstSlot), last = firstSlot + l.visibleSlots;
    const bool isSelected = workspace.selection.hasTrack (channel);

    if (shown > 0)
        drawRaised (g, l.slot (0).getUnion (l.slot (shown - 1)).toFloat(), isSelected ? shade::faceHover : shade::face, size::radiusControl);

    for (int row = 0; row < shown; ++row)
    {
        const int index = firstSlot + row;
        const auto box = l.slot (row);
        const auto& d = list[(std::size_t) index];
        const bool isChosen = workspace.selection.device() == d.number, isOver = hovered.slot == index && (hovered.part == Part::slot || hovered.part == Part::power);

        if (row + 1 < shown) drawGroove (g, box.withBottom (l.slot (row + 1).getY()), size::relatedGap, size::relatedGap);
        if (isChosen)       drawRaised (g, box.reduced (1, 0).toFloat(), shade::onFace, size::radiusItem);
        else if (isOver)    fillRounded (g, box.reduced (1).toFloat(), isSelected ? color::outlineHover : color::controlHover, size::radiusItem);

        auto text = box.withTrimmedLeft (widthMode == StripWidth::narrow ? 3 : 6).withTrimmedRight (1);
        g.setColour (isChosen ? color::ink : d.isBroken || ! d.isActive ? color::text2 : color::text);

        if (isOver)
        {
            drawIcon (g, Icon::power, box.withWidth (16).toFloat(), 11.0f);
            text = box.withTrimmedLeft (17).withTrimmedRight (1);
        }
        else if (widthMode != StripWidth::narrow)
        {
            // Where the glyph would cost the end of most names, a line in the device's hue takes its place.
            const auto& look = DeviceLook::of (d.type);
            const auto hue = ! d.isActive || d.isBroken ? color::text3 : isChosen ? color::ink : look.accent;
            const juce::Graphics::ScopedSaveState state (g);
            if (box.getWidth() >= roomForGlyph)
            {
                g.setColour (hue);
                drawGlyph (g, look.glyph, box.withWidth (18).toFloat().getCentre(), 11.0f);
                text = box.withTrimmedLeft (19).withTrimmedRight (1);
            }
            else drawPill (g, deviceLine (box), hue);
        }

        // The same space on the right as on the left, unless only that keeps the name whole.
        const auto name = displayName (d);
        if (const auto inside = text.withTrimmedRight (4); textFits (name, TextStyle::small, inside.getWidth()) || ! textFits (name, TextStyle::small, text.getWidth())) text = inside;
        drawText (g, name, TextStyle::small, text);
        if (! d.isActive) g.fillRect (text.getX(), box.getCentreY(), juce::jmin (text.getWidth(), juce::roundToInt (textWidth (name, TextStyle::small))), 1);
        if (d.isBroken) drawPill (g, deviceLine (box), color::record);
    }

    if (const int row = count - firstSlot; row >= 0 && row < l.visibleSlots) paintEmpty (g, l.slot (row), hovered.part == Part::add);

    // Marks at the ends say that there is more than fits.
    const auto mark = l.slots.withSizeKeepingCentre (12, 2).toFloat();
    if (firstSlot > 0) drawPill (g, mark.withY ((float) l.slots.getY() - 3.0f), color::text3);
    if (last < slotRows()) drawPill (g, mark.withY ((float) l.slots.getBottom()), color::text3);

    if (insertion >= firstSlot && insertion <= last)
        drawPill (g, l.slots.withHeight (2).translated (0, (insertion - firstSlot) * StripLayout::slotStep - 2).toFloat(), color::select);
}

/** A place for something new, which only shows itself fully under the pointer. */
void MixerStrip::paintEmpty (juce::Graphics& g, juce::Rectangle<int> area, bool isOver)
{
    if (isOver) drawSunk (g, area.toFloat(), size::radiusControl);
    g.setColour (isOver ? color::text : color::emptyMark);
    drawIcon (g, Icon::plus, area.toFloat(), 10.0f);
}

void MixerStrip::paintFaderArea (juce::Graphics& g, const StripLayout& l)
{
    // Short marks on both sides of the slot. A narrow strip has room for them only behind the cap.
    const PixelGrid grid (g);
    const auto middle = fader.getBounds().toFloat().getCentreX(), reach = widthMode == StripWidth::narrow ? 9.0f : 14.0f;

    for (double db : { 6.0, 0.0, -6.0, -12.0, -24.0, -36.0 })
    {
        const auto y = std::round (l.yOf (db));
        g.setColour (juce::exactlyEqual (db, 0.0) ? color::text3 : color::controlHover);
        for (const float x : { middle - reach, middle + reach - 5.0f }) g.fillRect (grid.across (x, y, 5.0f));
    }

    const auto& levels = workspace.levels.track (channel);
    const auto area = meterArea();
    const int bar = (area.getWidth() - 1) / 2;
    drawMeterBar (g, area.withWidth (bar).toFloat(), levels.left.level, levels.left.peak, true);
    drawMeterBar (g, area.withLeft (area.getRight() - bar).toFloat(), levels.right.level, levels.right.peak, true);

    if (levels.hasClipped) drawPill (g, area.withTop (area.getY() - 5).withHeight (3).toFloat(), color::record);
}

void MixerStrip::paintText (juce::Graphics& g, const StripLayout& l)
{
    const auto* t = workspace.scene.track (channel);

    if (! l.pan.isEmpty() && t != nullptr && widthMode != StripWidth::narrow)
    {
        g.setColour (color::text2);
        const int side = juce::roundToInt (std::abs (t->pan));
        drawText (g, side == 0 ? juce::String ("C") : (t->pan < 0 ? "L" : "R") + juce::String (side), TextStyle::small, l.pan.withLeft (pan.getRight() + 4));
    }

    const auto align = widthMode == StripWidth::narrow ? juce::Justification::centred : juce::Justification::centredLeft;
    g.setColour (color::text);
    drawText (g, decibelText (t != nullptr ? t->volume : workspace.scene.masterVolume()), TextStyle::small, l.level, align);

    const auto highest = workspace.levels.track (channel).highest;
    g.setColour (highest > -6.0f ? color::meterMid : color::text2);
    drawText (g, decibelText (highest), TextStyle::small, l.peak, align);

    if (t != nullptr)
    {
        const auto* parent = workspace.scene.track (t->parent);
        g.setColour (hovered.part == Part::output ? color::text : color::text2);
        drawText (g, parent != nullptr ? parent->name : juce::String ("Master"), TextStyle::small, l.output, align);
    }
}
}
