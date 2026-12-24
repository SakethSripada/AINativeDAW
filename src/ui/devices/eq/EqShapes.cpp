#include "EqShapes.h"
#include "EqGraph.h"
#include "ui/theme/Icons.h"
#include <array>
#include <cmath>

namespace daw::ui
{
using dsp::eq::BandType;

namespace
{
constexpr std::array order { BandType::lowCut, BandType::lowShelf, BandType::bell, BandType::highShelf, BandType::highCut, BandType::notch, BandType::bandPass, BandType::tilt, BandType::allPass };

/** From -1 to 1 in both directions, larger than life so that it can be told apart at this size. */
double heightOf (BandType type, double x)
{
    switch (type)
    {
        case BandType::lowCut:      return x < -0.2 ? (x + 0.2) * 1.25 : 0.0;
        case BandType::highCut:     return x > 0.2 ? (0.2 - x) * 1.25 : 0.0;
        case BandType::lowShelf:    return 0.6 / (1.0 + std::exp (x * 9.0));
        case BandType::highShelf:   return 0.6 / (1.0 + std::exp (-x * 9.0));
        case BandType::bell:        return 0.8 * std::exp (-x * x * 9.0);
        case BandType::notch:       return -0.9 * std::exp (-x * x * 60.0);
        case BandType::bandPass:    return 1.3 * std::exp (-x * x * 7.0) - 0.75;
        case BandType::tilt:        return x * 0.75;
        case BandType::allPass:     return 0.8 * std::sin (x * 7.0) * std::exp (-x * x * 5.0);
    }
    return 0.0;
}
}

EqShapes::EqShapes (ShownDevice& d, std::string_view parameter, juce::Colour c) : ParameterControl (d, parameter, "Shape"), bandColor (c)
{
    setTitle ("Shape");
    refresh();
}

void EqShapes::refresh()
{
    const int now = (int) (std::ranges::find (order, (BandType) juce::roundToInt (value())) - order.begin());
    if (std::exchange (shown, now) != now) repaint();
}

juce::Rectangle<int> EqShapes::cell (int place) const
{
    const int width = getWidth() - 4, count = (int) order.size();
    return juce::Rectangle<int>::leftTopRightBottom (2 + place * width / count, 2, 2 + (place + 1) * width / count, getHeight() - 2);
}

int EqShapes::placeAt (int x) const
{
    return juce::jlimit (0, (int) order.size() - 1, (x - 2) * (int) order.size() / juce::jmax (1, getWidth() - 4));
}

void EqShapes::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);
    for (int i = 0; i < (int) order.size(); ++i)
    {
        const auto area = cell (i).toFloat();
        if (i == shown)        drawRaised (g, area.withTrimmedRight (1.0f), isEnabled() ? shade::of (bandColor) : Shade (color::onButOff (bandColor)), size::radiusNote);
        else if (i == hovered) fillRounded (g, area.withTrimmedRight (1.0f).withTrimmedBottom (1.0f), color::control, size::radiusNote);

        juce::Path line;
        const float reach = area.getWidth() * 0.5f - 4.0f, middle = area.getCentreY();
        for (int k = 0; k <= 30; ++k)
        {
            const double x = k / 15.0 - 1.0;
            const juce::Point<float> p { area.getCentreX() - 0.5f + (float) x * reach, middle - (float) heightOf (order[(std::size_t) i], x) * 6.5f };
            if (k == 0) line.startNewSubPath (p); else line.lineTo (p);
        }
        g.setColour (i == shown ? color::ink : ! isEnabled() ? color::textOff : i == hovered ? color::text : color::text2);
        g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void EqShapes::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return showMenu ({});
    if (const int place = placeAt (e.x); isEnabled() && place != shown) device.set (id, (double) order[(std::size_t) place]);
}

void EqShapes::mouseMove (const juce::MouseEvent& e)
{
    const int place = placeAt (e.x);
    if (std::exchange (hovered, place) == place) return;
    setTooltip (toJuce (info().choices[(std::size_t) order[(std::size_t) place]]) + "\n" + toJuce (info().description) + " In commands: " + toJuce (id) + ".");
    repaint();
}

//==============================================================================
EqBandTabs::EqBandTabs()                { setTitle ("Bands"); }

void EqBandTabs::show (std::vector<int> used, int current)
{
    if (used == bands && current == chosen) return;
    bands = std::move (used);
    chosen = current;
    repaint();
}

juce::Rectangle<int> EqBandTabs::cell (int place) const
{
    const int pitch = juce::jmin (30, getWidth() / juce::jmax (1, (int) bands.size() + 1));
    return { place * pitch, 0, pitch, getHeight() };
}

int EqBandTabs::placeAt (int x) const
{
    const int place = x / juce::jmax (1, cell (0).getWidth());
    return x >= 0 && place <= (int) bands.size() ? place : -1;
}

void EqBandTabs::paint (juce::Graphics& g)
{
    for (std::size_t i = 0; i < bands.size(); ++i)
    {
        const auto area = cell ((int) i);
        const int band = bands[i];
        if (band == chosen) fillRounded (g, area.toFloat().reduced (1.0f, 0.0f), juce::Colours::white.withAlpha (0.12f), size::radiusItem);
        drawDot (g, area.toFloat().getCentre(), 16.0f, EqGraph::colorOf (band));
        g.setColour (color::ink);
        drawText (g, juce::String (band + 1), TextStyle::smallStrong, area, juce::Justification::centred);
    }

    if ((int) bands.size() == dsp::eq::numBands) return;
    g.setColour (color::text2);
    drawIcon (g, Icon::plus, cell ((int) bands.size()).toFloat(), 13.0f);
}

void EqBandTabs::mouseDown (const juce::MouseEvent& e)
{
    const int place = placeAt (e.x);
    if (place < 0) return;
    if (place < (int) bands.size()) { if (onChoose) onChoose (bands[(std::size_t) place]); }
    else if (onAdd) onAdd();
}

Hint EqBandTabs::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int place = placeAt (p.x);
    if (place < 0) return {};
    return place < (int) bands.size() ? Hint { "Band " + juce::String (bands[(std::size_t) place] + 1), { { "Click", "Show its settings" } } } : Hint { "New band", { { "Click", "Add it where there is room" } } };
}
}
