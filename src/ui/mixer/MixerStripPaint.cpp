#include "MixerStrip.h"
#include "ui/devices/DeviceActions.h"

namespace daw::ui
{
juce::Colour MixerStrip::ground() const
{
    if (workspace.selection.hasTrack (channel)) return colour::row;
    const auto* t = workspace.scene.track (channel);
    return t != nullptr && t->depth > 0 ? colour::grouped : colour::panel;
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
    g.fillAll (ground());
    g.setColour (t != nullptr ? t->colour : colour::on);
    g.fillRect (l.colour);

    if (g.clipRegionIntersects (l.slots.expanded (2, 4))) paintSlots (g, l);
    if (! isMaster() && g.clipRegionIntersects (l.sends)) paintSends (g, l);
    if (g.clipRegionIntersects (l.fader.withRight (getWidth()))) paintFaderArea (g, l);
    paintText (g, l);

    if (t != nullptr && g.clipRegionIntersects (l.toggles))
    {
        const bool isCurrent = workspace.selection.hasTrack (channel);
        const auto isOver = [&] (Part part) { return hovered.part == part || pressed.part == part; };
        if (const auto arm = toggleArea (Part::arm); ! arm.isEmpty()) drawLetterToggle (g, arm, "R", workspace.recording.isArmed (channel), colour::record, isOver (Part::arm), false, isCurrent);
        drawLetterToggle (g, toggleArea (Part::mute), "M", t->mute, colour::mute, isOver (Part::mute), t->isSilenced, isCurrent);
        drawLetterToggle (g, toggleArea (Part::solo), "S", t->solo, colour::solo, isOver (Part::solo), false, isCurrent);
    }

    g.setColour (colour::edge);
    g.fillRect (getWidth() - 1, 0, 1, getHeight());

    if (workspace.selection.track() == channel)
    {
        g.setColour (colour::select);
        g.drawRect (getLocalBounds().toFloat(), 1.5f);
    }
}

void MixerStrip::paintSlots (juce::Graphics& g, const StripLayout& l)
{
    const auto& list = devices();

    for (int row = 0; row < l.visibleSlots; ++row)
    {
        const int index = firstSlot + row;
        const auto box = l.slot (row);

        if (index < (int) list.size())
        {
            const auto& d = list[(std::size_t) index];
            const bool isSelected = workspace.selection.device() == d.number, isOver = hovered.slot == index && (hovered.part == Part::slot || hovered.part == Part::power);
            g.setColour (isSelected ? colour::on : isOver || workspace.selection.hasTrack (channel) ? colour::controlHover : colour::control);
            g.fillRoundedRectangle (box.toFloat(), size::radiusItem);

            auto text = box.withTrimmedLeft (widthMode == StripWidth::narrow ? 3 : 6).withTrimmedRight (2);
            g.setColour (isSelected ? colour::ink : d.isBroken || ! d.isActive ? colour::text2 : colour::text);

            if (isOver)
            {
                drawIcon (g, Icon::power, box.withWidth (16).toFloat(), 11.0f);
                text = box.withTrimmedLeft (17).withTrimmedRight (2);
            }

            const auto name = displayName (d);
            drawText (g, name, TextStyle::small, text);
            if (! d.isActive) g.fillRect (text.getX(), box.getCentreY(), juce::jmin (text.getWidth(), juce::roundToInt (textWidth (name, TextStyle::small))), 1);

            if (d.isBroken)
            {
                g.setColour (colour::record);
                g.fillRect (box.withWidth (2));
            }
        }
        else if (index == (int) list.size())
        {
            const bool isOver = hovered.part == Part::add;
            g.setColour (isOver ? colour::outlineHover : colour::outline);
            g.drawRoundedRectangle (box.toFloat().reduced (0.5f), size::radiusItem, 1.0f);
            g.setColour (isOver ? colour::text : colour::text3);
            drawIcon (g, Icon::plus, box.toFloat(), 10.0f);
        }
    }

    // Marks at the ends say that there is more than fits.
    g.setColour (colour::text2);
    if (firstSlot > 0) g.fillRect (l.slots.getCentreX() - 6, l.slots.getY() - 2, 12, 1);
    if (firstSlot + l.visibleSlots < slotRows()) g.fillRect (l.slots.getCentreX() - 6, l.slots.getBottom(), 12, 1);

    if (insertion >= firstSlot && insertion <= firstSlot + l.visibleSlots)
    {
        g.setColour (colour::select);
        g.fillRect (l.slots.getX(), l.slots.getY() + (insertion - firstSlot) * StripLayout::slotStep - 2, l.slots.getWidth(), 2);
    }
}

void MixerStrip::paintFaderArea (juce::Graphics& g, const StripLayout& l)
{
    for (double db : { 6.0, 0.0, -6.0, -12.0, -24.0, -36.0 })
    {
        g.setColour (juce::exactlyEqual (db, 0.0) ? colour::text2 : colour::outline);
        g.fillRect (fader.getX() + 3, juce::roundToInt (l.yOf (db)), fader.getWidth() - 6, 1);
    }

    const auto& levels = workspace.levels.track (channel);
    const auto area = meterArea();
    const int bar = (area.getWidth() - 1) / 2;
    drawMeterBar (g, area.withWidth (bar).toFloat(), levels.left.level, levels.left.peak, true);
    drawMeterBar (g, area.withLeft (area.getRight() - bar).toFloat(), levels.right.level, levels.right.peak, true);

    if (levels.hasClipped)
    {
        g.setColour (colour::record);
        g.fillRect (area.withTop (area.getY() - 5).withHeight (3));
    }
}

void MixerStrip::paintText (juce::Graphics& g, const StripLayout& l)
{
    const auto* t = workspace.scene.track (channel);
    const bool isStrong = t == nullptr || t->isGroup || workspace.selection.track() == channel;
    g.setColour (t != nullptr && (t->mute || t->isSilenced) ? colour::text3 : colour::text);
    drawText (g, channelName(), isStrong ? TextStyle::strong : TextStyle::body, l.name);

    if (! l.pan.isEmpty() && t != nullptr && widthMode != StripWidth::narrow)
    {
        g.setColour (colour::text2);
        const int side = juce::roundToInt (std::abs (t->pan));
        drawText (g, side == 0 ? juce::String ("C") : (t->pan < 0 ? "L" : "R") + juce::String (side), TextStyle::small, l.pan.withLeft (pan.getRight() + 4));
    }

    const auto align = widthMode == StripWidth::narrow ? juce::Justification::centred : juce::Justification::centredLeft;
    g.setColour (colour::text);
    drawText (g, decibelText (t != nullptr ? t->volume : workspace.scene.masterVolume()), TextStyle::small, l.level, align);

    const auto highest = workspace.levels.track (channel).highest;
    g.setColour (highest > -6.0f ? colour::meterMid : colour::text2);
    drawText (g, decibelText (highest), TextStyle::small, l.peak, align);

    if (t != nullptr)
    {
        const auto* parent = workspace.scene.track (t->parent);
        g.setColour (hovered.part == Part::output ? colour::text : colour::text2);
        drawText (g, parent != nullptr ? parent->name : juce::String ("Master"), TextStyle::small, l.output, align);
    }
}
}
