#include "CharacterCurve.h"
#include "dsp/devices/character/CharacterDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
dsp::GainCell::Settings cellOf (const ShownDevice& device)
{
    std::array<float, dsp::CharacterParameters::count> values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);
    return dsp::CharacterDevice::cellSettings (values);
}

CompressorBehavior characterBehavior()
{
    return { [] (const ShownDevice& d, float input) { return input - (float) dsp::GainCell::reductionFor (input, cellOf (d)); },
             [] (const ShownDevice& d) { return 1000.0f * (float) dsp::GainCell::attackSeconds (cellOf (d)); },
             [] (const ShownDevice& d) { return 1000.0f * (float) dsp::GainCell::releaseSeconds (cellOf (d)); } };
}

float CharacterCurve::outputFor (float input) const         { return characterBehavior().outputFor (device, input); }

void CharacterCurve::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    const float input = isPlaying ? juce::jlimit (quietest, 0.0f, device.meter (1)) : quietest, reduction = isPlaying ? device.meter (0) : 0.0f;

    if (std::abs (input - shownInput) > 0.1f || std::abs (reduction - shownReduction) > 0.1f)
    {
        const auto around = [this] { return juce::Rectangle<float> (14.0f, 14.0f).withCentre (dot()).getSmallestIntegerContainer(); };
        repaint (around());
        shownInput = input;
        shownReduction = reduction;
        repaint (around());
    }

    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> CharacterCurve::handles() const
{
    const float threshold = value ("threshold");
    return { { "Threshold", { xOf (threshold), yOf (outputFor (threshold)) }, { "threshold", [this] (float x) { return (double) ((1.0f - x / (float) getWidth()) * quietest); } }, {} } };
}

void CharacterCurve::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    for (float db = -45.0f; db < 0.0f; db += 15.0f)
    {
        g.fillRect (grid.down (xOf (db), 0.0f, (float) getHeight()));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }

    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawLine (0.0f, (float) getHeight(), (float) getWidth(), 0.0f, 1.0f);
}

void CharacterCurve::drawShape (juce::Graphics& g)
{
    juce::Path line;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        const float y = yOf (outputFor ((1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y); else line.lineTo ((float) x, y);
    }
    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}

void CharacterCurve::draw (juce::Graphics& g)
{
    if (shownInput > quietest) drawHandle (g, dot(), color::on, 9.0f);
}
}
