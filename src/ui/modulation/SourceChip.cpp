#include "SourceChip.h"

namespace daw::ui
{
SourceChip::SourceChip (int i, juce::String n, juce::Colour c) : id (i), label (std::move (n)), tint (c)     { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }

int SourceChip::idealWidth() const      { return juce::roundToInt (textWidth (label, TextStyle::smallStrong)) + 6 + 5 + 14; }

void SourceChip::setLevel (float l)
{
    const int pixels = juce::roundToInt (juce::jlimit (0.0f, 1.0f, l) * (float) levelArea().getWidth());
    if (std::exchange (level, pixels) != pixels) repaint (levelArea());
}

void SourceChip::mouseDown (const juce::MouseEvent& e)
{
    drag.press();
    if (e.mods.isPopupMenu() && onMenu) onMenu();
}

void SourceChip::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! onDrag) return;
    if (drag.move (e.getDistanceFromDragStart() >= size::dragThreshold)) onDrag (e.getScreenPosition());
}

/** Chooses only now, because what opens then would move the knobs from under a drag. */
void SourceChip::mouseUp (const juce::MouseEvent& e)
{
    const auto end = drag.release();
    if (end == HeldDrag::End::drop && onDrop) onDrop();
    if (end == HeldDrag::End::click && ! e.mods.isPopupMenu() && onChoose) onChoose();
}

void SourceChip::paint (juce::Graphics& g)
{
    const auto style = isChosen ? TextStyle::smallStrong : TextStyle::small;
    auto area = getLocalBounds();
    if (isChosen)            drawRaised (g, area.toFloat(), tint == colour::on ? shade::onFace : shade::of (tint), size::radiusNote);
    else if (isMouseOver())  fillRounded (g, area.toFloat(), colour::control, size::radiusNote);

    if (level)
    {
        const auto line = levelArea().toFloat();
        fillRounded (g, line, colour::deep, 1.0f);
        fillRounded (g, line.withWidth ((float) *level), isChosen ? colour::ink : tint, 1.0f);
        area.removeFromBottom (3);
    }

    // The dot and the name are centred together, closer to each other where there is little room.
    if (count > 0 && ! isChosen)
    {
        constexpr int dot = 6;
        const int width = juce::roundToInt (textWidth (label, style)), space = juce::jlimit (2, 5, getWidth() - dot - width - 2);
        area.removeFromLeft (juce::jmax (0, (getWidth() - dot - space - width) / 2));
        drawDot (g, area.removeFromLeft (dot).toFloat().getCentre(), (float) dot, tint);
        area.removeFromLeft (space);
        area.setWidth (juce::jmin (area.getWidth(), width + 1));
    }

    g.setColour (isChosen ? colour::ink : isMouseOver() || count > 0 ? colour::text : colour::text2);
    drawText (g, label, style, area, juce::Justification::centred);
}

Hint SourceChip::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { label + (count > 0 ? ", moves " + juce::String (count) : juce::String()), { { "Click", "Show" }, { "Drag onto a knob", "Modulate it" } } };
}
}
