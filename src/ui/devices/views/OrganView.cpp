#include "OrganView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
juce::Rectangle<float> DrawbarDisplay::knobOf (int bar) const
{
    const float width = juce::jmin (30.0f, cellWidth() - 6.0f), x = cellWidth() * ((float) bar + 0.5f);
    return { x - width * 0.5f, slotTop + value (idOf (bar)) / 8.0f * travel(), width, knobHeight };
}

std::vector<DeviceDisplay::Handle> DrawbarDisplay::handles() const
{
    std::vector<Handle> result;
    for (int i = 0; i < numDrawbars; ++i)
        result.push_back ({ "Drawbar " + toJuce (device.info (device.indexOf (idOf (i))).name), knobOf (i).getCentre(), {},
                            { idOf (i), [from = slotTop + knobHeight * 0.5f, height = travel()] (float y) { return juce::jlimit (0.0, 8.0, (double) ((y - from) / height * 8.0f)); } } });
    return result;
}

void DrawbarDisplay::draw (juce::Graphics& g)
{
    // As on the instrument: brown for what is below the note, white for its octaves, black for what lies between.
    static constexpr std::array<int, 9> family { 0, 0, 1, 1, 2, 1, 2, 2, 1 };
    const std::array<juce::Colour, 3> tints { juce::Colour (0xff8a5a3c), color::text, juce::Colour (0xff34373a) };

    for (int i = 0; i < numDrawbars; ++i)
    {
        const auto knob = knobOf (i);
        const float x = knob.getCentreX();

        // The part that is pulled out carries its numbers.
        drawSunk (g, { x - 7.0f, slotTop - 4.0f, 14.0f, travel() + knobHeight + 6.0f }, size::radiusNote);
        g.setColour (device.color());
        g.fillRect (x - 5.0f, slotTop - 2.0f, 10.0f, knob.getY() - slotTop + 4.0f);
        g.setColour (color::ink);
        for (int step = 1; step <= 8; ++step)
            if (const float y = slotTop + ((float) step - 0.5f) / 8.0f * travel(); y < knob.getY() - 3.0f)
                g.fillRect (x - 3.0f, y, 6.0f, 1.0f);

        drawRaised (g, knob, shade::of (tints[(std::size_t) family[(std::size_t) i]]), size::radiusItem);
        const auto cell = juce::Rectangle<float> (cellWidth() * (float) i, 0.0f, cellWidth(), 16.0f).toNearestInt();
        g.setColour (color::text2);
        drawText (g, toJuce (device.info (device.indexOf (idOf (i))).name), TextStyle::small, cell, juce::Justification::centred);
        g.setColour (color::text3);
        drawText (g, juce::String (value (idOf (i)), value (idOf (i)) == std::round (value (idOf (i))) ? 0 : 1), TextStyle::small, cell.withY (getHeight() - 17), juce::Justification::centred);
    }
}

//==============================================================================
OrganView::OrganView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (bars);
    addChoice ("percussion", "Overtone");
    addChoice ("vibrato", "Kind");
    addSwitch ("foldback", "Foldback");
    addKnobs ({ { "percussionLevel", "Level" }, { "percussionDecay", "Decay" }, { "vibratoRate", "Rate" }, { "click", "Click" }, { "leakage", "Leakage" },
                { "drive", "Drive" }, { "bass", "Bass" }, { "treble", "Treble" },
                { "velocity", "Dynamics" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "level", "Level" } });
    addSlider ("voices", "Voices");
}

void OrganView::refresh()
{
    DeviceView::refresh();
    bars.refresh();
    for (auto* id : { "percussionLevel", "percussionDecay" }) setUsed (id, device.choice ("percussion") != 0);
    setUsed ("vibratoRate", device.choice ("vibrato") != 0);
}

void OrganView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (380).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);
    bars.setBounds (area);

    const int rowHeight = headingHeight + ParameterKnob::cellHeight + 8;
    auto first = right.removeFromTop (rowHeight);

    auto percussion = first.removeFromLeft (108 + 10 + 130);
    addHeading ("Percussion", percussion.removeFromTop (headingHeight));
    placeKnobs (percussion.removeFromLeft (108).withHeight (ParameterKnob::cellHeight), { "percussionLevel", "percussionDecay" });
    percussion.removeFromLeft (10);
    dynamic_cast<ParameterChoice&> (control ("percussion")).setLabelWidth (56);
    place ("percussion", percussion.withTrimmedTop (10).withHeight (size::controlHeight));

    auto second = right.removeFromTop (rowHeight);
    auto wheels = second.removeFromLeft (118);
    addHeading ("Wheels and contacts", wheels.removeFromTop (headingHeight));
    placeKnobs (wheels.withHeight (ParameterKnob::cellHeight).withWidth (108), { "click", "leakage" });
    second.removeFromLeft (10);
    addHeading ("Vibrato", second.removeFromTop (headingHeight));
    placeKnobs (second.removeFromLeft (54).withHeight (ParameterKnob::cellHeight), { "vibratoRate" });
    second.removeFromLeft (8);
    dynamic_cast<ParameterChoice&> (control ("vibrato")).setLabelWidth (32);
    place ("vibrato", second.withTrimmedTop (10).withHeight (size::controlHeight));
    place ("foldback", first.withTrimmedLeft (10).withTrimmedTop (headingHeight + 10).withHeight (size::controlHeight));

    auto third = right.removeFromTop (rowHeight);
    addHeading ("Amplifier", third.removeFromTop (headingHeight).withWidth (150));
    addHeading ("Notes", third.withY (third.getY() - headingHeight).withHeight (headingHeight).withTrimmedLeft (162));
    const auto knobs = third.withHeight (ParameterKnob::cellHeight);
    placeKnobs (knobs.withWidth (162), { "drive", "bass", "treble" });
    placeKnobs (knobs.withTrimmedLeft (162).withWidth (216), { "velocity", "transpose", "tune", "level" });
    place ("voices", juce::Rectangle<int> (second.getX(), second.getY() + 38, second.getWidth(), ParameterSlider::height));
}
}
