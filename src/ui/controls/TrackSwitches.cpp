#include "TrackSwitches.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr float lampSize = 9.0f, dotSize = 8.0f, iconSize = 12.0f;

/** The ground of a switch, only while it is on or under the pointer. */
void drawGround (juce::Graphics& g, juce::Rectangle<int> area, bool isOn, juce::Colour onColor, bool isHovered)
{
    if (isOn)               fillRounded (g, area.toFloat(), onColor.withAlpha (isHovered ? 0.32f : 0.22f), size::radiusItem);
    else if (isHovered)     fillRounded (g, area.toFloat(), color::controlHover, size::radiusItem);
}
}

void drawLamp (juce::Graphics& g, juce::Rectangle<int> area, bool isOn, bool isSilenced, bool isHovered)
{
    if (isHovered) fillRounded (g, area.toFloat(), color::controlHover, size::radiusItem);
    const auto lamp = juce::Rectangle<float> (lampSize, lampSize).withCentre (area.toFloat().getCentre());

    if (isOn && ! isSilenced)
    {
        g.setColour (color::lamp.withAlpha (0.18f));
        g.fillEllipse (lamp.expanded (2.5f));
        g.setGradientFill ({ color::lamp.brighter (0.35f), lamp.getX(), lamp.getY(), color::lamp, lamp.getX(), lamp.getBottom(), false });
        g.fillEllipse (lamp);
        return;
    }

    g.setColour (color::deep);
    g.fillEllipse (lamp);
    g.setColour (isOn ? color::lamp.withAlpha (0.55f) : color::outlineHover);
    g.drawEllipse (lamp.reduced (0.6f), 1.2f);
}

void drawSoloSwitch (juce::Graphics& g, juce::Rectangle<int> area, bool isOn, bool isHovered)
{
    drawIconSwitch (g, area, Icon::headphones, isOn, color::solo, isHovered);
}

void drawRecordSwitch (juce::Graphics& g, juce::Rectangle<int> area, bool isOn, bool isHovered)
{
    drawGround (g, area, isOn, color::record, isHovered);
    const auto dot = juce::Rectangle<float> (dotSize, dotSize).withCentre (area.toFloat().getCentre());
    g.setColour (isOn || isHovered ? color::record : color::text2);
    if (isOn || isHovered) g.fillEllipse (dot); else g.drawEllipse (dot.reduced (0.7f), 1.4f);
}

void drawIconSwitch (juce::Graphics& g, juce::Rectangle<int> area, Icon icon, bool isOn, juce::Colour onColor, bool isHovered)
{
    drawGround (g, area, isOn, onColor, isHovered);
    g.setColour (isOn ? onColor : isHovered ? color::text : color::text2);
    drawIcon (g, icon, area.toFloat(), iconSize);
}
}
