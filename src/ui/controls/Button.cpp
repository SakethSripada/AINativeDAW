#include "Button.h"

namespace daw::ui
{
Button::Button (juce::String name, Icon i, juce::String l, Face f)
    : juce::Button (name), icon (i), label (std::move (l)), face (f)
{
    setTitle (name);
    if (label.isEmpty()) setTooltip (name);
    setMouseClickGrabsKeyboardFocus (false);
}

int Button::idealWidth() const
{
    if (label.isEmpty()) return 24;
    return 16 + juce::roundToInt (textWidth (label, TextStyle::body)) + (icon != Icon::none ? juce::roundToInt (iconSize) + 5 : 0);
}

void Button::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    const auto area = getLocalBounds().toFloat();
    const bool isOn = getToggleState();

    if (isOn)
        g.setColour (onColour);
    else if (! isEnabled())
        g.setColour (face == Face::solid ? colour::raised : juce::Colours::transparentBlack);
    else if (isDown)
        g.setColour (colour::controlPress);
    else if (isOver)
        g.setColour (face == Face::solid ? colour::controlHover : colour::control);
    else
        g.setColour (face == Face::solid ? colour::control : juce::Colours::transparentBlack);

    g.fillRoundedRectangle (area, size::radiusControl);

    const auto textColour = ! isEnabled() ? colour::textOff
                          : isOn ? colour::ink
                          : face == Face::solid || isOver || isDown ? colour::text : colour::text2;
    auto content = getLocalBounds();

    if (icon != Icon::none)
    {
        g.setColour (iconColour.isTransparent() || isOn || ! isEnabled() ? textColour : iconColour);
        const auto place = label.isEmpty() ? content : content.removeFromLeft (8 + juce::roundToInt (iconSize)).withTrimmedLeft (8);
        drawIcon (g, icon, place.toFloat(), iconSize, filled);
        if (label.isNotEmpty()) content.removeFromLeft (5);
    }

    if (label.isNotEmpty())
    {
        g.setColour (textColour);
        drawText (g, label, isOn ? TextStyle::strong : TextStyle::body, icon == Icon::none ? content : content.withTrimmedRight (6),
                  icon == Icon::none ? juce::Justification::centred : juce::Justification::centredLeft);
    }

    drawFocusRing (g, *this, area);
}

Hint Button::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    if (! isEnabled() && reason.isNotEmpty()) return { getName() + ": " + reason, {} };
    return { getName(), { { "Click", isToggleable() || getClickingTogglesState() ? "Switch" : "Run" } } };
}

void drawLetterToggle (juce::Graphics& g, juce::Rectangle<int> area, const char* letter, bool isOn, juce::Colour onColour, bool isHovered, bool isOutlined, bool isOnCurrentRow)
{
    const auto box = area.toFloat();
    g.setColour (isOn ? onColour : isHovered || isOnCurrentRow ? colour::controlHover : colour::control);
    g.fillRoundedRectangle (box, size::radiusItem);

    if (isOutlined && ! isOn)
    {
        g.setColour (onColour);
        g.drawRoundedRectangle (box.reduced (0.5f), size::radiusItem, 1.0f);
    }

    g.setColour (isOn ? colour::ink : isOutlined ? onColour : isHovered ? colour::text : colour::text2);
    drawText (g, letter, TextStyle::smallStrong, area, juce::Justification::centred);
}

void drawFocusRing (juce::Graphics& g, const juce::Component& c, juce::Rectangle<float> around, float radius)
{
    if (! c.hasKeyboardFocus (false)) return;
    g.setColour (colour::on);
    g.drawRoundedRectangle (around.reduced (1.0f), radius, 2.0f);
}
}
