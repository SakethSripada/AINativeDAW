#include "LevelViews.h"
#include "dsp/devices/saturator/SaturatorDevice.h"

namespace daw::ui
{
std::vector<DeviceDisplay::Handle> LimiterCurve::handles() const
{
    const float ceiling = value ("ceiling"), corner = juce::jlimit (quietest, loudest, ceiling - value ("gain"));
    const auto gainAt = [this, ceiling] (float x) { return (double) (ceiling - (quietest + x / (float) getWidth() * (loudest - quietest))); };
    const auto ceilingAt = [this] (float y) { return (double) (loudest - y / (float) getHeight() * (loudest - quietest)); };
    return { { "Gain", { xOf (corner), yOf (ceiling) }, { "gain", gainAt }, {} },
             { "Ceiling", { (float) getWidth() - 6.0f, yOf (ceiling) }, {}, { "ceiling", ceilingAt } } };
}

void LimiterCurve::draw (juce::Graphics& g)
{
    g.setColour (colour::line);
    for (float db = -30.0f; db < loudest; db += 6.0f)
    {
        g.setColour (db == 0.0f ? colour::outline : colour::line);
        g.fillRect (std::floor (xOf (db)), 0.0f, 1.0f, (float) getHeight());
        g.fillRect (0.0f, std::floor (yOf (db)), (float) getWidth(), 1.0f);
    }

    g.setColour (colour::outlineHover);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, (float) getHeight(), (float) getWidth(), 0.0f }, dashes, 2);

    const float gain = value ("gain"), ceiling = value ("ceiling");
    juce::Path line;
    line.startNewSubPath (0.0f, yOf (juce::jmin (ceiling, quietest + gain)));
    line.lineTo (xOf (juce::jmax (quietest, ceiling - gain)), yOf (ceiling));
    line.lineTo ((float) getWidth(), yOf (ceiling));
    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (2.0f));
}

LimiterView::LimiterView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (curve);
    addAndMakeVisible (history);
    addKnobs ({ { "gain", "Gain" }, { "ceiling", "Ceiling" }, { "release", "Release" }, { "lookahead", "Lookahead" }, { "stereoLink", "Link" }, { "clipAmount", "Soft clip" } });
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("truePeak", "True peak");
    addSwitch ("matchLoudness", "Match loudness");
}

void LimiterView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    history.refresh();
    setUsed ("release", ! device.isOn ("autoRelease"));

    const auto loudness = [&] (std::size_t meter) { const float v = device.meter (meter); return v > -70.0f ? decibelText (v) : decibelText (-100.0); };
    const std::array<juce::String, 4> now { loudness (3), loudness (4), device.meter (5) > 0.0f ? decibelText (device.meter (5)) : juce::String ("0.0"), loudness (1) };
    if (std::exchange (shown, now) != now) repaint (readout);
}

void LimiterView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    auto area = readout;
    const char* names[] { "Short term", "Integrated", "Range", "Output peak" };
    const char* units[] { " LUFS", " LUFS", " LU", " dB" };

    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        auto row = area.removeFromTop (19);
        g.setColour (colour::text2);
        drawText (g, names[i], TextStyle::small, row);
        g.setColour (colour::text);
        drawText (g, shown[i] + units[i], TextStyle::small, row, juce::Justification::centredRight);
    }
}

void LimiterView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    auto knobs = area.removeFromBottom (ParameterKnob::cellHeight);
    area.removeFromBottom (8);
    readout = area.removeFromRight (130);
    area.removeFromRight (14);
    curve.setBounds (area.removeFromLeft (area.getHeight()));
    area.removeFromLeft (8);
    history.setBounds (area);

    placeKnobs (knobs, { "gain", "ceiling", "release", "lookahead", "stereoLink", "clipAmount" });
    for (auto [id, width] : { std::pair { "autoRelease", 90 }, std::pair { "truePeak", 74 }, std::pair { "matchLoudness", 104 } })
    {
        place (id, choices.removeFromLeft (width));
        choices.removeFromLeft (size::gap);
    }
}

//==============================================================================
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
    g.setColour (colour::outline);
    g.fillRect (0.0f, std::floor (half), width, 1.0f);
    g.fillRect (std::floor (width * 0.5f), 0.0f, 1.0f, (float) getHeight());
    g.setColour (colour::outlineHover);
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

    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (2.0f));
    g.setColour (colour::text3);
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
    area.removeFromRight (16);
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
    g.setColour (colour::outline);
    g.fillRect (std::floor (middle), 0.0f, 1.0f, height);
    for (float side : { -1.0f, 1.0f }) g.fillRect (std::floor (middle + side * reach * 0.5f), 18.0f, 1.0f, height - 40.0f);
    g.fillRect (10.0f, height - 12.0f, width - 20.0f, 1.0f);

    // How far each side reaches, lowered by the balance.
    const float spread = reach * value ("width") / 200.0f, balance = value ("balance") * 0.01f;
    const float left = 1.0f - juce::jmax (0.0f, balance), right = 1.0f - juce::jmax (0.0f, -balance), top = 22.0f, floor = height - 24.0f;
    juce::Path shape;
    shape.startNewSubPath (middle - spread, floor);
    shape.lineTo (middle - spread, floor - (floor - top) * left);
    shape.lineTo (middle + spread, floor - (floor - top) * right);
    shape.lineTo (middle + spread, floor);
    shape.closeSubPath();
    g.setColour (device.colour().withAlpha (0.3f));
    g.fillPath (shape);
    g.setColour (device.colour());
    g.strokePath (shape, juce::PathStrokeType (1.5f));

    g.setColour (colour::text3);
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
