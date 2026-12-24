#include "ClipperPicture.h"
#include "dsp/devices/clipper/ClipperDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
float ClipperWaves::ceilingHeight() const
{
    const float matched = isMatched() ? value ("input") : 0.0f;
    return heightOf (juce::Decibels::decibelsToGain (value ("ceiling") - matched) * outputGain());
}

std::vector<DeviceDisplay::Handle> ClipperWaves::handles() const
{
    const float full = heightOf (outputGain() * juce::Decibels::decibelsToGain (isMatched() ? -value ("input") : 0.0f));
    const auto ceilingAt = [this, full] (float y) { return (double) juce::Decibels::gainToDecibels (juce::jmax (0.001f, (middle() - y) / full)); };
    const juce::Point<float> exact { (float) getWidth() - 9.0f, middle() - ceilingHeight() };
    return { { "Ceiling", { exact.x, juce::jmax (9.0f, exact.y) }, {}, { "ceiling", ceilingAt }, false, false, exact } };
}

void ClipperWaves::draw (juce::Graphics& g)
{
    WaveHistory::draw (g);
    const PixelGrid grid (g);
    g.setColour (color::select.withAlpha (0.75f));
    for (float side : { -1.0f, 1.0f }) g.fillRect (grid.across (0.0f, middle() + side * ceilingHeight(), (float) getWidth()));
}

//==============================================================================
ClipperCurve::ClipperCurve (ShownDevice& d) : DeviceDisplay (d), spare (std::make_unique<dsp::ClipperDevice>())
{
    keepLayers (0.10f);
    spare->prepare ({ 48000.0, 1024 });
}

void ClipperCurve::valuesChanged()
{
    // The curve alone: bands, matching and the blend would only blur the picture.
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& info = device.info (i);
        const bool isCurve = info.id == "input" || info.id == "ceiling" || info.id == "knee";
        spare->setParameter ((std::size_t) i, isCurve ? device.value (i) : info.defaultValue);
    }
    spare->reset();

    // Each level is held for a moment, since what is quicker rings in the filters.
    std::array<float, 1024> left {}, right {};
    const int hold = 6, latency = spare->latencySamples();
    for (int i = 0; i < (int) left.size(); ++i) left[(std::size_t) i] = right[(std::size_t) i] = most * juce::jmin (1.0f, (float) i / (float) (numPoints * hold - 1));
    dsp::Block block { left.data(), right.data(), (int) left.size() };
    spare->process (block);
    for (int i = 0; i < numPoints; ++i) output[(std::size_t) i] = left[(std::size_t) juce::jmin ((int) left.size() - 1, i * hold + latency)];
}

std::vector<DeviceDisplay::Handle> ClipperCurve::handles() const
{
    // The corner is where the input reaches the ceiling, and the knee how far below that it begins.
    const float ceiling = juce::Decibels::decibelsToGain (value ("ceiling")), gain = juce::Decibels::decibelsToGain (value ("input"));
    const float corner = xOf (ceiling / gain);
    const auto inputAt = [this, ceiling] (float x) { return (double) juce::Decibels::gainToDecibels (ceiling / juce::jmax (0.001f, x / (float) getWidth() * most)); };
    const float y = juce::jmax (9.0f, yOf (ceiling));
    return { { "Input", { juce::jlimit (12.0f, (float) getWidth() - 10.0f, corner), y }, { "input", inputAt }, {}, false, false, juce::Point<float> { corner, y } } };
}

void ClipperCurve::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (float level : { 0.25f, 0.5f, 1.0f })
    {
        g.setColour (juce::Colours::white.withAlpha (level == 1.0f ? 0.12f : 0.045f));
        g.fillRect (grid.across (0.0f, yOf (level), (float) getWidth()));
        g.fillRect (grid.down (xOf (level), 0.0f, (float) getHeight()));
    }
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawLine (xOf (0.0f), yOf (0.0f), xOf (most), yOf (most), 1.0f);
    g.setColour (color::text2);
    drawText (g, "Out", TextStyle::small, { 8, 4, 40, 14 });
    drawText (g, "In", TextStyle::small, { getWidth() - 40, getHeight() - 17, 32, 14 }, juce::Justification::centredRight);
}

void ClipperCurve::drawShape (juce::Graphics& g)
{
    juce::Path line;
    for (int i = 0; i < numPoints; ++i)
    {
        const juce::Point<float> p { xOf (most * (float) i / (float) (numPoints - 1)), yOf (juce::jlimit (0.0f, most, output[(std::size_t) i])) };
        if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
    }
    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}
}
