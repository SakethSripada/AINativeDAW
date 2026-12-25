#include "MixerStrip.h"
#include "devices/DevicePlugin.h"
#include "ui/devices/DeviceActions.h"
#include "ui/theme/DeviceLook.h"
#include "ui/theme/Icons.h"

/** The inserts of a strip: one plate with grooves between the devices, below a plus that never moves. */
namespace daw::ui
{
namespace
{
constexpr float mostReduction = 18.0f;          // decibels, for the whole width of a slot
}

/** Repaints only the slots whose bar has changed by a pixel. */
void MixerStrip::showReductions()
{
    if (slotMeters.empty() || layout().visibleSlots == 0) return;
    const auto& list = devices();

    for (auto& m : slotMeters)
    {
        // Undo can put a new object in the place of an old one.
        if (m.plugin == nullptr) m.plugin = workspace.session.project().device (m.device);
        const auto* device = dynamic_cast<const devices::DevicePlugin*> (m.plugin.get());
        const float decibels = device != nullptr ? device->reduction() : 0.0f;
        const int width = layout().slots.getWidth() - 6, pixels = juce::roundToInt (juce::jmin (1.0f, decibels / mostReduction) * (float) width);
        if (std::exchange (m.pixels, pixels) == pixels) continue;
        const auto place = std::find_if (list.begin(), list.end(), [&] (auto& d) { return d.number == m.device; });
        const int row = (int) (place - list.begin()) - firstSlot;
        if (row >= 0 && row < layout().visibleSlots) repaint (layout().slot (row));
    }
}

void MixerStrip::paintScrollMarks (juce::Graphics& g, juce::Rectangle<int> rows, bool hasMoreAbove, bool hasMoreBelow)
{
    const auto mark = rows.withSizeKeepingCentre (14, 2).toFloat();
    if (hasMoreAbove) drawPill (g, mark.withY ((float) rows.getY() - 2.0f), color::text2);
    if (hasMoreBelow) drawPill (g, mark.withY ((float) rows.getBottom()), color::text2);
}

void MixerStrip::paintSlots (juce::Graphics& g, const StripLayout& l)
{
    paintEmpty (g, l.addSlot, hovered.part == Part::add);

    const auto& list = devices();
    const int count = (int) list.size(), shown = juce::jlimit (0, l.visibleSlots, count - firstSlot), last = firstSlot + l.visibleSlots;
    const bool isSelected = workspace.selection.hasTrack (channel);
    if (shown > 0) drawRaised (g, l.slot (0).getUnion (l.slot (shown - 1)).toFloat(), isSelected ? shade::faceHover : shade::face, size::radiusControl);

    for (int row = 0; row < shown; ++row)
    {
        const int index = firstSlot + row;
        const auto box = l.slot (row);
        if (row + 1 < shown) drawGroove (g, box.withBottom (l.slot (row + 1).getY()), size::relatedGap, size::relatedGap);
        paintSlot (g, box, list[(std::size_t) index], hovered.slot == index && (hovered.part == Part::slot || hovered.part == Part::power || hovered.part == Part::source));
    }

    paintScrollMarks (g, l.slots, firstSlot > 0, last < count);
    if (insertion >= firstSlot && insertion <= last)
        drawPill (g, l.slots.withHeight (2).translated (0, (insertion - firstSlot) * StripLayout::slotStep - 2).toFloat(), color::select);
}

void MixerStrip::paintSlot (juce::Graphics& g, juce::Rectangle<int> box, const DeviceItem& d, bool isOver)
{
    const bool isChosen = workspace.selection.device() == d.number, isOff = ! d.isActive || d.isBroken;
    if (isChosen)       drawRaised (g, box.reduced (1, 0).toFloat(), shade::onFace, size::radiusItem);
    else if (isOver)    fillRounded (g, box.reduced (1).toFloat(), color::controlHover, size::radiusItem);

    // The mark in the color of the device is the switch, and says so under the pointer.
    const auto ink = isChosen ? color::ink : isOff ? color::text3 : color::text;
    const auto& look = DeviceLook::of (d.type);
    const bool isPower = isOver && ! (isNarrow() && hovered.part != Part::power);
    const auto glyph = isNarrow() && ! isPower ? box : box.withWidth (18);
    g.setColour (isChosen || isOff || isPower ? ink : look.accent);
    if (isPower) drawIcon (g, Icon::power, glyph.toFloat(), 11.0f); else drawPill (g, glyph.toFloat().withSizeKeepingCentre (3.0f, 11.0f), isChosen || isOff ? ink : look.accent);

    const auto* source = workspace.scene.track (d.listensTo);
    const auto mark = box.withLeft (box.getRight() - (isNarrow() ? 9 : 12));

    if (! isNarrow())
    {
        // The same space on the right as on the left, unless only that keeps the name whole.
        const auto text = box.withTrimmedLeft (19).withRight (source != nullptr ? mark.getX() : box.getRight() - 2);
        const auto name = displayName (d);
        g.setColour (ink);
        drawText (g, name, TextStyle::small, text);
        if (! d.isActive) g.fillRect (text.getX(), box.getCentreY(), juce::jmin (text.getWidth(), juce::roundToInt (textWidth (name, TextStyle::small))), 1);
    }

    if (d.isBroken) drawPill (g, box.withWidth (2).translated (1, 0).reduced (0, 4).toFloat(), color::record);

    // A ring in the color of the track that it listens to.
    if (source != nullptr)
    {
        drawDot (g, mark.toFloat().getCentre(), 8.0f, source->color);
        drawDot (g, mark.toFloat().getCentre(), 3.5f, isChosen ? color::on : color::deep);
    }

    // By how much it turns down now, from the right as such meters go.
    const auto meter = std::find_if (slotMeters.begin(), slotMeters.end(), [&] (auto& m) { return m.device == d.number; });
    if (meter != slotMeters.end() && meter->pixels > 0 && ! isOff)
        drawPill (g, box.reduced (3, 0).removeFromBottom (3).removeFromRight (meter->pixels).withTrimmedBottom (1).toFloat(), isChosen ? color::meterHigh : color::reduction);
}
}
