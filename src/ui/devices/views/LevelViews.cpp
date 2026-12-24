#include "LevelViews.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
SaturatorCurve::SaturatorCurve (ShownDevice& d) : DeviceDisplay (d), spare (dsp::SaturatorDevice::create())
{
    spare->prepare ({ 48000.0, 512 });
}

void SaturatorCurve::valuesChanged()
{
    // The curve alone: what splits, delays or levels the sound around it would only blur the picture.
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& info = device.info (i);
        const bool isCurve = info.id == "curve" || info.id == "drive" || info.id == "ceiling" || info.id == "softness" || info.id == "bias";
        spare->setParameter ((std::size_t) i, isCurve ? device.value (i) : info.id == "autoGain" || info.id == "quality" ? 0.0f : info.defaultValue);
    }

    spare->reset();
    std::array<float, 512> left {}, right {};
    const int start = 180 + spare->latencySamples();                        // a trough of the sine
    for (int i = 0; i < 512; ++i) left[(std::size_t) i] = right[(std::size_t) i] = (float) std::sin (juce::MathConstants<double>::pi * i / points);

    dsp::Block block { left.data(), right.data(), 512 };
    spare->process (block);
    for (int i = 0; i < points; ++i) output[(std::size_t) i] = left[(std::size_t) juce::jmin (511, start + i)];
}

std::vector<DeviceDisplay::Handle> SaturatorCurve::handles() const
{
    const float half = (float) getHeight() * 0.5f, inside = (half - 6.0f) / tallest, ceiling = juce::Decibels::decibelsToGain (value ("ceiling"));
    return { { "Ceiling", { (float) getWidth() - 8.0f, half - ceiling * inside }, {}, { "ceiling", [half, inside] (float y) { return (double) juce::Decibels::gainToDecibels ((half - y) / inside); } } },
             { "Drive", { (float) getWidth() * (0.5f + 0.5f * (1.0f - value ("drive") / 48.0f) * 0.96f), half }, { "drive", [width = (float) getWidth()] (float x) { return 48.0 * (1.0 - (x / width - 0.5) / 0.48); } }, {} } };
}

void SaturatorCurve::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), half = (float) getHeight() * 0.5f, inside = (half - 6.0f) / tallest;
    const PixelGrid grid (g);
    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, half, width));
    g.fillRect (grid.down (width * 0.5f, 0.0f, (float) getHeight()));
    g.setColour (color::outline);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, half + inside, width, half - inside }, dashes, 2);

    juce::Path line;
    for (int i = 0; i < points; ++i)
    {
        // The input is part of a sine, so the points are close together at both ends.
        const float input = -(float) std::cos (juce::MathConstants<double>::pi * i / points);
        const juce::Point<float> p { (0.5f + 0.5f * input) * width, half - juce::jlimit (-tallest, tallest, output[(std::size_t) i]) * inside };
        if (i == 0) line.startNewSubPath (p);
        else        line.lineTo (p);
    }

    drawLitCurve (g, line, device.color(), 0.0f, half, false);
    g.setColour (color::text3);
    drawText (g, "In", TextStyle::small, { getWidth() - 24, juce::roundToInt (half) + 2, 20, 14 }, juce::Justification::centredRight);
    drawText (g, "Out", TextStyle::small, { getWidth() / 2 + 4, 2, 30, 14 });
}

SaturatorView::SaturatorView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (curve);
    addChoice ("curve", "Curve");
    addChoice ("quality", "Oversampling");
    addKnobs ({ { "drive", "Drive" }, { "ceiling", "Ceiling" }, { "softness", "Softness" }, { "bias", "Bias" }, { "tone", "Tone" }, { "lowLimit", "Above" }, { "highLimit", "Below" }, { "mix", "Mix" }, { "output", "Output" } });
    addSwitch ("autoGain", "Auto gain");
    addSwitch ("strictCeiling", "Strict ceiling");
    addSwitch ("linearPhase", "Linear phase");
}

void SaturatorView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    setUsed ("softness", device.choice ("curve") == dsp::SaturatorParameters::clip);
}

void SaturatorView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (310).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);
    curve.setBounds (area);

    auto top = right.removeFromTop (size::controlHeight);
    place ("curve", top.removeFromLeft (130));
    top.removeFromLeft (10);
    place ("quality", top);
    right.removeFromTop (10);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "drive", "ceiling", "softness", "bias", "tone" });
    right.removeFromTop (6);
    auto headings = right.removeFromTop (headingHeight);
    addHeading ("Distort only", headings.withWidth (120));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "lowLimit", "highLimit", "", "mix", "output" });

    auto switches = right.removeFromBottom (size::controlHeight);
    for (auto [id, width] : { std::pair { "autoGain", 72 }, std::pair { "strictCeiling", 92 }, std::pair { "linearPhase", 88 } })
    {
        place (id, switches.removeFromLeft (width));
        switches.removeFromLeft (size::gap);
    }
}

//==============================================================================
std::vector<DeviceDisplay::Handle> StereoField::handles() const
{
    const float middle = (float) getWidth() * 0.5f, reach = middle - 10.0f, y = (float) getHeight() * 0.5f;
    return { { "Width", { middle + reach * value ("width") / 200.0f, y }, { "width", [middle, reach] (float x) { return 200.0 * (x - middle) / reach; } }, {} },
             { "Balance", { middle + reach * value ("balance") * 0.01f, (float) getHeight() - 12.0f }, { "balance", [middle, reach] (float x) { return 100.0 * (x - middle) / reach; } }, {} } };
}

void StereoField::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), middle = width * 0.5f, reach = middle - 10.0f, height = (float) getHeight();
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float side : { -1.0f, 1.0f }) g.fillRect (grid.down (middle + side * reach * 0.5f, 18.0f, height - 40.0f));
    g.setColour (color::line);
    g.fillRect (grid.down (middle, 0.0f, height));
    drawPill (g, { 10.0f, height - 13.0f, width - 20.0f, 3.0f }, color::deep);

    // How far each side reaches, lowered by the balance.
    const float spread = reach * value ("width") / 200.0f, balance = value ("balance") * 0.01f;
    const float left = 1.0f - juce::jmax (0.0f, balance), right = 1.0f - juce::jmax (0.0f, -balance), top = 22.0f, floor = height - 24.0f;
    juce::Path shape;
    shape.startNewSubPath (middle - spread, floor);
    shape.lineTo (middle - spread, floor - (floor - top) * left);
    shape.lineTo (middle + spread, floor - (floor - top) * right);
    shape.lineTo (middle + spread, floor);
    drawLitCurve (g, shape, device.color(), top, floor);

    g.setColour (color::text3);
    drawText (g, "Left", TextStyle::small, { 6, 3, 40, 14 });
    drawText (g, "Right", TextStyle::small, { getWidth() - 46, 3, 40, 14 }, juce::Justification::centredRight);
}

UtilityView::UtilityView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (field);
    addKnobs ({ { "gain", "Gain" }, { "balance", "Balance" }, { "width", "Width" }, { "bassFreq", "Bass below" } });
    addChoice ("channels", "Channels");
    addSwitch ("bassMono", "Bass in mono");
    addSwitch ("invertLeft", "Invert left");
    addSwitch ("invertRight", "Invert right");
}

void UtilityView::refresh()
{
    DeviceView::refresh();
    field.refresh();
    setUsed ("bassFreq", device.isOn ("bassMono"));
}

void UtilityView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto last = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    auto first = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "gain", "balance", "width", "bassFreq" });
    area.removeFromBottom (8);
    field.setBounds (area);

    place ("bassMono", first.removeFromRight (98));
    place ("channels", first.withWidth (170));
    place ("invertRight", last.removeFromRight (98));
    last.removeFromRight (size::gap);
    place ("invertLeft", last.removeFromRight (98));
}
}
