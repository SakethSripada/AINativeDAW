#include "RotaryView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void CabinetDisplay::refresh()
{
    DeviceDisplay::refresh();
    std::array<float, 4> now;
    for (std::size_t i = 0; i < now.size(); ++i) now[i] = device.meter (i);
    if (std::exchange (turning, now) != now) repaint();
}

/** They stand on an arc in front of the cabinet, up to opposite sides of it. */
juce::Point<float> CabinetDisplay::microphone (float side) const
{
    const float angle = side * value ("width") * 0.01f * juce::MathConstants<float>::halfPi, far = nearestMicrophone() + value ("distance") * 0.01f * reachOfMicrophones();
    return center() + juce::Point<float> (std::sin (angle), std::cos (angle)) * far;
}

std::vector<DeviceDisplay::Handle> CabinetDisplay::handles() const
{
    // Around the cabinet opens the pair, and away from it moves both back.
    const auto valuesAt = [middle = center(), nearest = nearestMicrophone(), reach = reachOfMicrophones()] (juce::Point<float> p)
    {
        const auto away = p - middle;
        const float angle = std::atan2 (std::abs (away.x), away.y) / juce::MathConstants<float>::halfPi;
        return juce::Point<double> (juce::jlimit (0.0, 100.0, 100.0 * (double) angle), juce::jlimit (0.0, 100.0, 100.0 * (double) ((away.getDistanceFromOrigin() - nearest) / reach)));
    };
    return { { .name = "Microphones", .at = microphone (1.0f), .x = { "width", {} }, .y = { "distance", {} }, .valuesAt = valuesAt } };
}

void CabinetDisplay::draw (juce::Graphics& g)
{
    const auto middle = center();
    const float size = radius();
    drawRaised (g, juce::Rectangle<float> (2.3f * size, 2.3f * size).withCentre (middle).constrainedWithin (getLocalBounds().toFloat().reduced (3.0f)), shade::faceOff, size::radiusSheet);
    fillRounded (g, juce::Rectangle<float> (2.0f * size, 2.0f * size).withCentre (middle), color::deep, size);

    const auto at = [&] (float turns, float far) { return middle + juce::Point<float> (std::sin (turns * juce::MathConstants<float>::twoPi), std::cos (turns * juce::MathConstants<float>::twoPi)) * far; };

    // The drum fills the cabinet and lets the lows out on one side; the horn has two mouths, of which one is only a weight.
    juce::Path scoop;
    scoop.addCentredArc (middle.x, middle.y, size * 0.9f, size * 0.9f, 0.0f, juce::MathConstants<float>::pi - (turning[1] + 0.16f) * juce::MathConstants<float>::twoPi,
                         juce::MathConstants<float>::pi - (turning[1] - 0.16f) * juce::MathConstants<float>::twoPi, true);
    g.setColour (device.color().withAlpha (0.45f));
    g.strokePath (scoop, juce::PathStrokeType (size * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path horn;
    horn.startNewSubPath (middle);
    for (int i = -6; i <= 6; ++i) horn.lineTo (at (turning[0] + (float) i * 0.012f, size * 0.74f));
    horn.closeSubPath();
    g.setColour (device.color());
    g.fillPath (horn);
    g.setColour (color::outlineHover);
    g.drawLine ({ middle, at (turning[0] + 0.5f, size * 0.6f) }, 5.0f);
    drawDot (g, middle, 12.0f, color::text2);

    for (float side : { -1.0f, 1.0f })
    {
        const auto place = microphone (side);
        g.setColour (color::line);
        g.drawLine ({ place, middle + (place - middle) * (size / middle.getDistanceFrom (place)) }, 1.0f);
        if (side < 0) drawDot (g, place, 9.0f, color::text2);
    }

    const auto speeds = juce::String (turning[2], 1) + " Hz", drum = juce::String (turning[3], 1) + " Hz";
    g.setColour (device.color());
    drawText (g, "Horn " + speeds, TextStyle::small, { 6, 4, 90, 14 });
    g.setColour (color::text2);
    drawText (g, "Drum " + drum, TextStyle::small, { 6, 18, 90, 14 });
}

//==============================================================================
RotaryView::RotaryView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (cabinet);
    addChoice ("speed", "Speed");
    addSwitch ("wheel", "Wheel Switches");
    addKnobs ({ { "hornSlow", "Slow" }, { "hornFast", "Fast" }, { "hornRise", "Rise" }, { "drumSlow", "Slow" }, { "drumFast", "Fast" }, { "drumRise", "Rise" },
                { "drive", "Drive" }, { "balance", "Balance" }, { "highCut", "High cut" }, { "distance", "Distance" }, { "width", "Width" }, { "room", "Room" }, { "mix", "Mix" }, { "output", "Output" } });
}

void RotaryView::refresh()
{
    DeviceView::refresh();
    cabinet.refresh();
}

void RotaryView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (340).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto top = area.removeFromTop (size::controlHeight);
    dynamic_cast<ParameterChoice&> (control ("speed")).setLabelWidth (42);
    place ("speed", top.removeFromLeft (130));
    place ("wheel", top.removeFromRight (108));
    area.removeFromTop (6);
    cabinet.setBounds (area);

    const auto section = [&] (const char* heading, juce::Rectangle<int> part, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, part.removeFromTop (headingHeight));
        placeKnobs (part.withHeight (ParameterKnob::cellHeight), ids);
    };
    const int rowHeight = headingHeight + ParameterKnob::cellHeight + 8;

    auto first = right.removeFromTop (rowHeight);
    section ("Horn", first.removeFromLeft (162), { "hornSlow", "hornFast", "hornRise" });
    section ("Drum", first.removeFromRight (162), { "drumSlow", "drumFast", "drumRise" });
    auto second = right.removeFromTop (rowHeight);
    section ("Cabinet", second.removeFromLeft (162), { "drive", "balance", "highCut" });
    section ("Microphones", second.removeFromRight (162), { "distance", "width", "room" });
    section ("Level", right.removeFromTop (rowHeight).withWidth (108), { "mix", "output" });
}
}
