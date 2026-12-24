#pragma once

#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** At the edge of the note grid: how many notes lie beyond it. A click leads there. */
class HiddenNotes final : public juce::Button
{
public:
    explicit HiddenNotes (bool above) : juce::Button (above ? "Notes above" : "Notes below"), isAbove (above) { setWantsKeyboardFocus (false); }

    void setCount (int count)
    {
        setVisible (count > 0);
        if (count <= 0 || std::exchange (shown, count) == count) return;
        text = juce::String (count) + (count == 1 ? " note " : " notes ") + (isAbove ? "above" : "below");
        setTitle (text);
        repaint();
    }

    int idealWidth() const          { return juce::roundToInt (textWidth (text, TextStyle::small)) + 34; }

    void paintButton (juce::Graphics& g, bool isOver, bool) override
    {
        auto area = getLocalBounds();
        fillRounded (g, area.toFloat(), isOver ? color::raised.brighter (0.1f) : color::raised, size::radiusControl);
        g.setColour (isOver ? color::text : color::text2);

        const auto tip = area.removeFromLeft (24).toFloat().getCentre();
        const float side = isAbove ? 1.0f : -1.0f;
        juce::Path arrow;
        arrow.startNewSubPath (tip.x - 4.0f, tip.y + 2.0f * side);
        arrow.lineTo (tip.x, tip.y - 2.0f * side);
        arrow.lineTo (tip.x + 4.0f, tip.y + 2.0f * side);
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        drawText (g, text, TextStyle::small, area);
    }

private:
    const bool isAbove;
    int shown = 0;
    juce::String text;
};
}
