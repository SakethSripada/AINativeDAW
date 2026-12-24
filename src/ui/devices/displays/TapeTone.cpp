#include "TapeTone.h"
#include "dsp/devices/tape/Magnetics.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
double TapeTone::gainAt (double hz) const
{
    dsp::tape::Values values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);

    const auto cut = [&] (dsp::tape::Parameter p, float off, bool isLow)
    {
        if (values[p] == off) return 0.0;
        const double ratio = isLow ? values[p] / hz : hz / values[p];
        return -10.0 * std::log10 (1.0 + std::pow (ratio, 4));
    };

    return dsp::tape::Magnetics::responseDb (values, hz) + cut (dsp::tape::lowCut, dsp::tape::lowCutOff, true) + cut (dsp::tape::highCut, dsp::tape::highCutOff, false);
}

std::vector<DeviceDisplay::Handle> TapeTone::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float y = (float) getHeight() * 0.5f;
    const auto at = [axis] (float x) { return axis.frequencyAt (x); };
    return { { "Low cut", { juce::jmax (8.0f, axis.xOf (value ("lowCut"))), y }, { "lowCut", at }, {} },
             { "High cut", { juce::jmin ((float) getWidth() - 8.0f, axis.xOf (value ("highCut"))), y }, { "highCut", at }, {} } };
}

void TapeTone::drawGround (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (PixelGrid (g).across (0.0f, (float) getHeight() * 0.5f, (float) getWidth()));
    g.setColour (color::text2);
    drawText (g, "Tone", TextStyle::small, { 10, 5, 60, 14 });
}

void TapeTone::drawShape (juce::Graphics& g)
{
    const float middle = (float) getHeight() * 0.5f, perDb = middle / range;
    const FrequencyAxis axis { (float) getWidth() };
    juce::Path line;
    for (float x = 0.0f; x <= (float) getWidth(); x += 2.0f)
    {
        const float y = middle - juce::jlimit (-range * 1.2f, range, (float) gainAt (axis.frequencyAt (x))) * perDb;
        if (x == 0.0f) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}
}
