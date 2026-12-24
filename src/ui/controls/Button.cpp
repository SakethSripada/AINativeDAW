#include "Button.h"

namespace daw::ui
{
Button::Button (juce::String name, Icon i, juce::String l, Face f)
    : juce::Button (name), icon (i), label (std::move (l)), face (f)
{
    setTitle (name);
    if (label.isEmpty()) setTooltip (name);
    setMouseClickGrabsKeyboardFocus (false);
    setHasFocusOutline (true);
}

int Button::idealWidth() const
{
    if (label.isEmpty()) return 24;
    return 16 + juce::roundToInt (textWidth (label, isHeading ? TextStyle::strong : TextStyle::body)) + (icon != Icon::none ? juce::roundToInt (iconSize) + 5 : 0);
}

void Button::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    const auto area = getLocalBounds().toFloat();
    const bool isOn = getToggleState();
    const float radius = face == Face::cell ? size::radiusNote : size::radiusControl;

    if (isOn && ! isEnabled())
        fillRounded (g, area.withTrimmedBottom (1.0f), colour::onButOff (onColour), radius);
    else if (isOn)
        drawRaised (g, area, onColour == colour::on ? shade::onFace : shade::of (onColour), radius);
    else if (face == Face::solid)
    {
        if (! isEnabled())  fillRounded (g, area.withTrimmedBottom (1.0f), shade::faceOff.top, size::radiusControl);
        else if (isDown)    drawSunk (g, area, size::radiusControl, shade::facePress.top);
        else                drawRaised (g, area, isOver ? shade::faceHover : shade::face, size::radiusControl);
    }
    else if (isEnabled() && isDown)
        drawSunk (g, area, radius, shade::facePress.top);
    else if (isEnabled() && isOver)
        fillRounded (g, area.withTrimmedBottom (1.0f), colour::control, radius);

    const auto textColour = isOn ? colour::ink
                          : ! isEnabled() ? colour::textOff
                          : face == Face::solid || isHeading || isOver || isDown ? colour::text : colour::text2;
    auto content = getLocalBounds();

    if (icon != Icon::none)
    {
        g.setColour (iconColour.isTransparent() || isOn || ! isEnabled() ? textColour : iconColour);
        const int width = 8 + juce::roundToInt (iconSize);
        const auto place = label.isEmpty() ? content : isIconLast ? content.removeFromRight (width).withTrimmedRight (8) : content.removeFromLeft (width).withTrimmedLeft (8);
        drawIcon (g, icon, place.toFloat(), iconSize, filled);
        if (label.isNotEmpty()) isIconLast ? content.removeFromRight (5) : content.removeFromLeft (5);
    }

    if (label.isNotEmpty())
    {
        g.setColour (textColour);
        const auto style = face == Face::cell ? TextStyle::small : isOn || isHeading ? TextStyle::strong : TextStyle::body;
        drawText (g, label, style, icon == Icon::none ? content : isIconLast ? content.withTrimmedLeft (6) : content.withTrimmedRight (6),
                  icon == Icon::none ? juce::Justification::centred : isIconLast && face != Face::solid ? juce::Justification::centredRight : juce::Justification::centredLeft);
    }
}

Hint Button::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    if (! isEnabled() && reason.isNotEmpty()) return { getName() + ": " + reason, {} };
    return { getName(), { { "Click", isToggleable() || getClickingTogglesState() ? "Switch" : "Run" } } };
}

void drawLetterGroup (juce::Graphics& g, juce::Rectangle<int> around)
{
    drawSunk (g, around.withBottom (around.getBottom() + 1).toFloat(), size::radiusItem, colour::ground.withAlpha (0.55f));
}

void drawLetterToggle (juce::Graphics& g, juce::Rectangle<int> area, const char* letter, bool isOn, juce::Colour onColour, bool isHovered, bool isOutlined)
{
    const auto box = area.toFloat();
    if (isOn)               drawRaised (g, box, shade::of (onColour), size::radiusItem);
    else if (isHovered)     fillRounded (g, box, colour::controlHover, size::radiusItem);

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
    drawSolidRing (g, around, radius, colour::on);
}
}
