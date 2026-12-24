#include "Fader.h"

namespace daw::ui
{
namespace
{
/** Two curved halves with a waist between them, which read as a solid cap. */
void drawCap (juce::Graphics& g, juce::Rectangle<float> cap, bool isHovered, bool isEnabled)
{
    const auto lit = [&] (juce::uint32 c) { return juce::Colour (c).interpolatedWith (juce::Colours::white, isHovered ? 0.08f : 0.0f); };
    const float middle = cap.getCentreY(), radius = size::radiusItem;

    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), radius);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (cap.translated (0.0f, 1.0f).withTrimmedBottom (1.0f), radius);

    juce::ColourGradient halves (lit (0xff666b71), 0.0f, cap.getY(), lit (0xff4b5055), 0.0f, cap.getBottom(), false);
    halves.addColour (0.499, lit (0xff45494e));
    halves.addColour (0.501, lit (0xff33363a));
    g.setGradientFill (halves);
    g.fillRoundedRectangle (cap, radius);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.30f), cap.getY(), juce::Colours::white.withAlpha (0.03f), cap.getBottom()));
    g.drawRoundedRectangle (cap.reduced (0.5f), radius - 0.5f, 1.0f);
    g.setColour (isEnabled ? color::on : color::textOff);
    g.fillRoundedRectangle (cap.getX() + 2.0f, middle - 1.0f, cap.getWidth() - 4.0f, 2.0f, 1.0f);
}
}

void drawRailFader (juce::Graphics& g, juce::Rectangle<int> area, double fraction, bool isHovered, bool isEnabled)
{
    const auto rail = area.withSizeKeepingCentre (area.getWidth(), 3).toFloat();
    const auto x = rail.getX() + (float) fraction * rail.getWidth();
    drawPill (g, rail, color::deep);
    drawPill (g, rail.withRight (x), isEnabled ? color::railFill : color::textOff);

    const auto thumb = juce::Rectangle<float> (6.0f, 12.0f).withCentre ({ x, rail.getCentreY() + 0.5f });      // with its shade
    const auto face = isHovered ? Shade (juce::Colours::white, color::on) : Shade (juce::Colour (0xfff8f3e8), juce::Colour (0xffcfcabd));
    drawRaised (g, thumb, isEnabled ? face : Shade (color::textOff), 2.0f);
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
    const auto x = area.getCentreX(), half = (float) capHeight / 2.0f;
    drawPill (g, { x - 2.0f, half - 2.0f, 4.0f, area.getHeight() - (float) capHeight + 4.0f }, color::deep);
    if (isAutomated()) drawAutomationMark (g, { x, area.getBottom() - 3.0f });

    const auto y = half + (1.0f - (float) fraction()) * (area.getHeight() - (float) capHeight);
    const auto cap = juce::Rectangle<float> ((float) capWidth, (float) capHeight).withCentre ({ x, y });
    const bool isLit = isMouseOverOrDragging();
    drawCached (g, PixelGrid (g), ImageCache::Kind::faderCap, cap.withTrimmedBottom (-2.0f), { isLit, isEnabled() },
                [&] (juce::Graphics& to, juce::Rectangle<float> r) { drawCap (to, r.withTrimmedBottom (2.0f), isLit, isEnabled()); });
    drawFocusRing (g, *this, cap.expanded (3.0f), size::radiusItem + 3.0f);
}
}
