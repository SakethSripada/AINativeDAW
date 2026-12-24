#include "SamplerWave.h"
#include "dsp/devices/sampler/SamplerParameters.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
bool SamplerWave::isLooped() const          { return device.choice ("loopMode") != (int) dsp::sampler::LoopMode::off; }

std::vector<DeviceDisplay::Handle> SamplerWave::handles() const
{
    if (sample == nullptr) return {};
    const auto line = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (id)), 0.0f }, positionAxis (id), {}, true }; };

    std::vector<Handle> result { line ("Start", "start"), line ("End", "end") };
    if (isLooped())
    {
        // Points at the bottom, so that they can be told from the ends and taken when they are in the same place.
        const auto point = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (id)), (float) getHeight() - 8.0f }, positionAxis (id), {} }; };
        result.push_back (point ("Loop start", "loopStart"));
        result.push_back (point ("Loop end", "loopEnd"));
    }

    return result;
}

void SamplerWave::draw (juce::Graphics& g)          { if (sample == nullptr) drawWords (g); }
void SamplerWave::drawShape (juce::Graphics& g)     { if (sample != nullptr) drawSample (g, outline()); }

void SamplerWave::drawSample (juce::Graphics& g, const SampleOutline& wave)
{
    const float height = (float) getHeight();
    const auto area = getLocalBounds().toFloat().withTrimmedTop (loopBar).reduced (0.0f, 5.0f);
    const int from = juce::roundToInt (xOf (value ("start"))), to = juce::roundToInt (xOf (value ("end")));
    const float gain = device.isOn ("normalize") && sample->peak() > 0.0f ? 1.0f / sample->peak() : 1.0f;
    const auto tint = device.color();
    const PixelGrid grid (g);

    if (isLooped())
    {
        const float left = xOf (value ("loopStart")), right = xOf (value ("loopEnd"));
        g.setGradientFill (juce::ColourGradient::vertical (tint.withAlpha (0.24f), 0.0f, tint.withAlpha (0.06f), height));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (left, 0.0f, right, height));
        g.setColour (tint.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (left, 0.0f, right, loopBar));
        for (float x : { left, right }) g.fillRect (grid.down (x, 0.0f, height));
        g.setColour (color::ink);
        if (right - left > 40.0f) drawText (g, "Loop", TextStyle::smallStrong, juce::Rectangle<float>::leftTopRightBottom (left + 8.0f, 0.0f, right, loopBar).toNearestInt());
    }

    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (grid.across (0.0f, area.getCentreY(), (float) getWidth()));
    g.setColour (color::thumb);
    wave.draw (g, area, 0, from, gain);
    wave.draw (g, area, juce::jmax (from, to), getWidth(), gain);
    juce::ColourGradient body (tint.darker (0.35f), 0.0f, area.getY(), tint.darker (0.35f), 0.0f, area.getBottom(), false);
    body.addColour (0.5, tint.interpolatedWith (juce::Colours::white, 0.25f));
    g.setGradientFill (body);
    wave.draw (g, area, from, to, gain);
}
}
