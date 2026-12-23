#include "Fader.h"

namespace daw::ui
{
void drawRailFader (juce::Graphics& g, juce::Rectangle<int> area, double fraction, bool isHovered, bool isEnabled)
{
    const auto rail = area.withSizeKeepingCentre (area.getWidth(), 2).toFloat();
    const auto x = rail.getX() + (float) fraction * rail.getWidth();

    g.setColour (colour::trough);
    g.fillRect (rail);
    g.setColour (isEnabled ? colour::text2 : colour::textOff);
    g.fillRect (rail.withRight (x));
    g.setColour (! isEnabled ? colour::textOff : isHovered ? colour::select : colour::text);
    g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, 10.0f).withCentre ({ x, rail.getCentreY() }), 1.0f);
}

Fader::Fader (ValueSpec s, Direction d) : ValueControl (std::move (s)), direction (d) {}

void Fader::resized()
{
    // One pixel of drag is one pixel of cap.
    setTravel (juce::jmax (1, direction == Direction::vertical ? getHeight() - capHeight : getWidth() - railCap));
}

void Fader::paint (juce::Graphics& g)
{
    if (direction == Direction::horizontal)
        return drawRailFader (g, getLocalBounds().reduced (railCap / 2, 0), fraction(), isMouseOverOrDragging(), isEnabled());

    const auto area = getLocalBounds().toFloat();
    const auto x = area.getCentreX();
    g.setColour (colour::trough);
    g.fillRoundedRectangle (x - 1.5f, (float) capHeight / 2.0f, 3.0f, area.getHeight() - (float) capHeight, 1.5f);

    const auto y = (float) capHeight / 2.0f + (1.0f - (float) fraction()) * (area.getHeight() - (float) capHeight);
    const auto cap = juce::Rectangle<float> ((float) capWidth, (float) capHeight).withCentre ({ x, y });
    g.setColour (isMouseOverOrDragging() ? colour::controlHover.brighter (0.15f) : colour::controlHover);
    g.fillRoundedRectangle (cap, size::radiusControl);
    g.setColour (colour::edge.withAlpha (0.5f));
    for (const float offset : { -8.0f, -5.0f, 5.0f, 8.0f }) g.fillRect (cap.getX() + 4.0f, y + offset - 0.5f, cap.getWidth() - 8.0f, 1.0f);
    g.setColour (colour::on);
    g.fillRect (cap.getX(), y - 1.0f, cap.getWidth(), 2.0f);
    drawFocusRing (g, *this, cap.expanded (3.0f));
}
}
