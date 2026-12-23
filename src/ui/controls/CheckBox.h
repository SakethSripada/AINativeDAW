#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
inline constexpr float checkBoxSize = 13.0f;

/** The box alone, for lists that draw their own rows. */
inline void drawCheckBox (juce::Graphics& g, juce::Rectangle<float> area, bool isOn, bool isOver, juce::Colour fill = colour::on)
{
    const auto box = area.withSizeKeepingCentre (checkBoxSize, checkBoxSize);
    g.setColour (isOn ? fill : colour::canvas);
    g.fillRoundedRectangle (box, size::radiusItem);

    if (isOn)
    {
        g.setColour (colour::ink);
        drawIcon (g, Icon::check, box, checkBoxSize - 2.0f);
    }
    else
    {
        g.setColour (isOver ? colour::text2 : colour::outlineHover);
        g.drawRoundedRectangle (box.reduced (0.5f), size::radiusItem, 1.0f);
    }
}

/** A choice between on and off, with a sentence that says what on means. */
class CheckBox final : public juce::Button
{
public:
    explicit CheckBox (const juce::String& text) : juce::Button (text)     { setClickingTogglesState (true); }

    int idealWidth() const      { return (int) checkBoxSize + 8 + (int) std::ceil (textWidth (getButtonText(), TextStyle::body)) + 2; }

    void paintButton (juce::Graphics& g, bool isOver, bool) override
    {
        auto area = getLocalBounds();
        const auto box = area.removeFromLeft ((int) checkBoxSize).toFloat();
        if (! isEnabled()) g.setOpacity (0.5f);
        drawCheckBox (g, box, getToggleState(), isOver, isEnabled() ? colour::on : colour::textOff);
        g.setColour (isEnabled() ? colour::text : colour::textOff);
        drawText (g, getButtonText(), TextStyle::body, area.withTrimmedLeft (8));
        if (hasKeyboardFocus (false)) drawFocusRing (g, *this, box.withSizeKeepingCentre (checkBoxSize, checkBoxSize));
    }
};
}
