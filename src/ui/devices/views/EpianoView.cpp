#include "EpianoView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
juce::Point<float> PickupDisplay::pickup() const
{
    return { tipX() + 14.0f + value ("pickupDistance") * 0.7f, restY() + value ("pickupPosition") * 0.32f };
}

std::vector<DeviceDisplay::Handle> PickupDisplay::handles() const
{
    return { { "Pickup", pickup(),
               { "pickupDistance", [from = tipX() + 14.0f] (float x) { return juce::jlimit (0.0, 100.0, (double) ((x - from) / 0.7f)); } },
               { "pickupPosition", [from = restY()] (float y) { return juce::jlimit (0.0, 100.0, (double) ((y - from) / 0.32f)); } } } };
}

void PickupDisplay::draw (juce::Graphics& g)
{
    drawSpectrum (g, getLocalBounds().toFloat().withTrimmedTop (pictureHeight));

    const bool isReed = device.choice ("model") == 1;
    const float from = 26.0f, tip = tipX(), y = restY();
    g.setColour (color::recess);
    g.fillRect (0.0f, 0.0f, (float) getWidth(), pictureHeight);

    // How far a hard note swings.
    juce::Path swing;
    swing.startNewSubPath (from + 14.0f, y);
    swing.quadraticTo ((from + tip) * 0.5f, y - 2.0f, tip, y - 15.0f);
    swing.lineTo (tip, y + 15.0f);
    swing.quadraticTo ((from + tip) * 0.5f, y + 2.0f, from + 14.0f, y);
    g.setColour (device.color().withAlpha (0.16f));
    g.fillPath (swing);

    // The block that holds it, the tone bar over a tine, and the bar itself.
    drawRaised (g, { from - 14.0f, y - 14.0f, 28.0f, 28.0f }, shade::face, size::radiusItem);
    if (! isReed) drawPill (g, { from, y - 24.0f, (tip - from) * 0.86f, 6.0f }, color::outlineHover);
    drawPill (g, { from + 8.0f, y - (isReed ? 2.5f : 1.5f), tip - from - 8.0f, isReed ? 5.0f : 3.0f }, device.color());
    if (isReed) fillRounded (g, { tip - 16.0f, y - 6.0f, 14.0f, 6.0f }, color::text2, size::radiusNote);
    else        fillRounded (g, { tip - 30.0f, y - 4.0f, 10.0f, 8.0f }, color::text2, size::radiusNote);

    // The hammer below, rounder the softer it is.
    const float hammer = (from + tip) * 0.42f, hard = value ("hardness") * 0.01f;
    fillRounded (g, { hammer - 8.0f, y + 20.0f, 16.0f, 14.0f }, color::railFill.interpolatedWith (color::text, hard), 7.0f - 5.0f * hard, topCorners);
    g.setColour (color::outlineHover);
    g.fillRect (hammer - 2.0f, y + 34.0f, 4.0f, pictureHeight - y - 34.0f);

    // The pickup: a pole that comes to an edge, in its coil. Of a reed it is a plate with a slot.
    const auto at = pickup();
    if (isReed)
    {
        g.setColour (color::text2);
        g.fillRect (at.x + 6.0f, at.y - 26.0f, 5.0f, 20.0f);
        g.fillRect (at.x + 6.0f, at.y + 6.0f, 5.0f, 20.0f);
    }
    else
    {
        juce::Path pole;
        pole.addTriangle (at.x + 4.0f, at.y, at.x + 18.0f, at.y - 8.0f, at.x + 18.0f, at.y + 8.0f);
        g.setColour (color::text2);
        g.fillPath (pole);
        drawRaised (g, { at.x + 18.0f, at.y - 13.0f, 30.0f, 26.0f }, shade::face, size::radiusItem);
    }

    g.setColour (color::line);
    g.drawHorizontalLine (juce::roundToInt (y), tip + 2.0f, at.x + 4.0f);
    g.setColour (color::text3);
    drawText (g, "Attack", TextStyle::small, { 6, (int) pictureHeight + 2, 50, 14 });
    g.setColour (device.color());
    drawText (g, "Ring", TextStyle::small, { 50, (int) pictureHeight + 2, 50, 14 });
}

//==============================================================================
EpianoView::EpianoView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (display);
    addChoice ("model");
    addChoice ("tremolo", "Tremolo");
    addKnobs ({ { "hardness", "Hammer" }, { "bell", "Bell" }, { "pickupPosition", "Position" }, { "pickupDistance", "Distance" }, { "decay", "Decay" }, { "damper", "Damper" },
                { "keyNoise", "Key noise" }, { "damperNoise", "Thud" }, { "wear", "Wear" },
                { "drive", "Drive" }, { "bass", "Bass" }, { "treble", "Treble" }, { "tremoloRate", "Rate" }, { "tremoloDepth", "Depth" },
                { "velocity", "Dynamics" }, { "touch", "Touch" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "stretch", "Stretch" }, { "width", "Width" }, { "level", "Level" } });
    addSlider ("voices", "Voices");
}

void EpianoView::refresh()
{
    DeviceView::refresh();
    display.refresh();
    for (auto* id : { "tremoloRate", "tremoloDepth" }) setUsed (id, device.choice ("tremolo") != 0);
}

void EpianoView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (486).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    place ("model", area.removeFromTop (size::controlHeight).withWidth (110));
    area.removeFromTop (6);
    display.setBounds (area);

    const auto section = [&] (const char* heading, juce::Rectangle<int> part, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, part.removeFromTop (headingHeight));
        placeKnobs (part.withHeight (ParameterKnob::cellHeight), ids);
    };
    const int rowHeight = headingHeight + ParameterKnob::cellHeight + 8;

    section ("Tine and pickup", right.removeFromTop (rowHeight).withWidth (324), { "hardness", "bell", "pickupPosition", "pickupDistance", "decay", "damper" });
    section ("Mechanics", juce::Rectangle<int> (right.getX() + 324, right.getY() - rowHeight, 162, rowHeight), { "keyNoise", "damperNoise", "wear" });

    auto middle = right.removeFromTop (rowHeight);
    section ("Amplifier", middle.removeFromLeft (162), { "drive", "bass", "treble" });
    middle.removeFromLeft (16);
    auto tremolo = middle.removeFromLeft (108);
    section ("Tremolo", tremolo, { "tremoloRate", "tremoloDepth" });
    middle.removeFromLeft (14);
    dynamic_cast<ParameterChoice&> (control ("tremolo")).setLabelWidth (52);
    place ("tremolo", middle.withTrimmedTop (headingHeight + 6).withHeight (size::controlHeight).withWidth (150));
    place ("voices", middle.withTrimmedTop (headingHeight + 36).withHeight (ParameterSlider::height).withWidth (150));

    section ("Notes", right.removeFromTop (rowHeight).withWidth (378), { "velocity", "touch", "transpose", "tune", "stretch", "width", "level" });
}
}
