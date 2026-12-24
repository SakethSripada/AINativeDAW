#include "MalletView.h"
#include "dsp/devices/mallet/MalletModels.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
bool StrikeDisplay::isString() const        { return dsp::mallet::buildOf (device.choice ("model")).shape == dsp::mallet::Shape::string; }
bool StrikeDisplay::isRound() const         { return dsp::mallet::buildOf (device.choice ("model")).shape == dsp::mallet::Shape::round; }

std::vector<DeviceDisplay::Handle> StrikeDisplay::handles() const
{
    const juce::Point<float> at { middle() + reach() * value ("position") * 0.01f, 34.0f - value ("hardness") * 0.24f };
    return { { isString() ? "Finger" : "Mallet", at,
               { "position", [from = middle(), width = reach()] (float x) { return juce::jlimit (0.0, 100.0, (double) ((x - from) / width * 100.0f)); } },
               { "hardness", [] (float y) { return juce::jlimit (0.0, 100.0, (double) ((34.0f - y) / 0.24f)); } } } };
}

void StrikeDisplay::draw (juce::Graphics& g)
{
    drawSpectrum (g, getLocalBounds().toFloat().withTrimmedTop (pictureHeight));
    g.setColour (color::recess);
    g.fillRect (0.0f, 0.0f, (float) getWidth(), pictureHeight);

    const float left = middle() - reach(), right = middle() + reach(), at = middle() + reach() * value ("position") * 0.01f;
    const auto tint = device.color();

    if (isString())
    {
        // Pulled out of its line where the finger is, between the two bridges.
        const float pull = 9.0f;
        juce::Path line;
        line.startNewSubPath (left, barY);
        line.lineTo (at, barY - pull);
        line.lineTo (right, barY);
        g.setColour (tint);
        g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
        for (float x : { left, right })
        {
            juce::Path bridge;
            bridge.addTriangle (x - 7.0f, barY + 14.0f, x + 7.0f, barY + 14.0f, x, barY);
            g.setColour (color::text2);
            g.fillPath (bridge);
        }
    }
    else if (isRound())
    {
        juce::Path bell;
        bell.startNewSubPath (left, barY + 12.0f);
        bell.quadraticTo (left + reach() * 0.35f, barY - 14.0f, middle(), barY - 12.0f);
        bell.quadraticTo (right - reach() * 0.35f, barY - 14.0f, right, barY + 12.0f);
        g.setColour (tint);
        g.strokePath (bell, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        drawRaised (g, { left, barY - 5.0f, right - left, 12.0f }, shade::of (tint), size::radiusItem);
        for (float x : { middle() - reach() * 0.55f, middle() + reach() * 0.55f }) drawDot (g, { x, barY + 1.0f }, 5.0f, color::ink.withAlpha (0.5f));
        if (value ("motorDepth") > 0.0f)
        {
            g.setColour (color::text3);
            for (int i = 0; i < 3; ++i) g.drawEllipse (juce::Rectangle<float> (18.0f, 5.0f).withCentre ({ middle() + (float) (i - 1) * 40.0f, barY + 16.0f }), 1.0f);
        }
    }

    // The handle is the head of the mallet; a hard one is held higher.
    const float y = 34.0f - value ("hardness") * 0.24f;
    g.setColour (color::outlineHover);
    g.drawLine (at, y, at + 34.0f, juce::jmax (2.0f, y - 14.0f), 2.0f);
    drawDot (g, { at, y }, 14.0f, color::railFill.interpolatedWith (color::text, value ("hardness") * 0.01f));

    g.setColour (color::text3);
    drawText (g, "Attack", TextStyle::small, { 6, (int) pictureHeight + 2, 50, 14 });
    g.setColour (tint);
    drawText (g, "Ring", TextStyle::small, { 50, (int) pictureHeight + 2, 50, 14 });
}

//==============================================================================
MalletView::MalletView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (display);
    addChoice ("model");
    addSwitch ("ring", "Let Ring");
    addKnobs ({ { "hardness", "Hardness" }, { "position", "Position" }, { "noise", "Noise" },
                { "decay", "Decay" }, { "tone", "Tone" }, { "stiffness", "Stiffness" }, { "body", "Body" }, { "release", "Release" },
                { "motorRate", "Rate" }, { "motorDepth", "Depth" },
                { "velocity", "Dynamics" }, { "touch", "Touch" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "width", "Width" }, { "level", "Level" } });
    addSlider ("voices", "Voices");
}

void MalletView::refresh()
{
    DeviceView::refresh();
    display.refresh();
    setUsed ("release", ! device.isOn ("ring"));
    setUsed ("body", dsp::mallet::buildOf (device.choice ("model")).body[0].level > 0.0f);
    setUsed ("motorRate", device.value ("motorDepth") > 0.0f);
}

void MalletView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (378).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto top = area.removeFromTop (size::controlHeight);
    place ("model", top.removeFromLeft (150));
    top.removeFromLeft (size::gap);
    place ("ring", top.removeFromLeft (70));
    place ("voices", top.removeFromRight (100).withSizeKeepingCentre (100, ParameterSlider::height));
    area.removeFromTop (6);
    display.setBounds (area);

    const auto section = [&] (const char* heading, juce::Rectangle<int> part, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, part.removeFromTop (headingHeight));
        placeKnobs (part.withHeight (ParameterKnob::cellHeight), ids);
    };
    const int rowHeight = headingHeight + ParameterKnob::cellHeight + 8;

    auto first = right.removeFromTop (rowHeight);
    section ("Stroke", first.removeFromLeft (162), { "hardness", "position", "noise" });
    first.removeFromLeft (54);
    section ("Motor", first.withWidth (108), { "motorRate", "motorDepth" });
    section ("Material", right.removeFromTop (rowHeight).withWidth (270), { "decay", "tone", "stiffness", "body", "release" });
    section ("Notes", right.removeFromTop (rowHeight).withWidth (324), { "velocity", "touch", "transpose", "tune", "width", "level" });
}
}
