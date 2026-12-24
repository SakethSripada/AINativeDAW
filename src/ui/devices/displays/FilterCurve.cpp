#include "FilterCurve.h"
#include "dsp/devices/filter/FilterDevice.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace daw::ui
{
FilterCurve::FilterCurve (ShownDevice& d) : DeviceDisplay (d), spare (dsp::FilterDevice::create())
{
    keepLayers (0.12f);
    spare->prepare ({ d.sampleRate(), 512 });
}

void FilterCurve::valuesChanged()
{
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& id = device.info (i).id;
        const bool movesCutoff = id == "envAmount" || id == "lfoAmount" || id == "keyTracking" || id == "bypass";
        spare->setParameter ((std::size_t) i, movesCutoff ? 0.0f : device.value (i));
    }

    spare->reset();
    response.measure (device.sampleRate(), [this] (float* left, float* right)
    {
        for (int at = 0; at < MeasuredResponse::length; at += 512)
        {
            dsp::Block block { left + at, right + at, 512 };
            spare->process (block);
        }
    });

    line = response.pathFor ((float) getWidth(), (float) getHeight() * 0.4f, (float) getHeight() / 60.0f);
}

void FilterCurve::refresh()
{
    DeviceDisplay::refresh();

    const bool isMoving = device.workspace.transport.isPlaying() && (value ("envAmount") != 0.0f || value ("lfoAmount") != 0.0f || value ("keyTracking") != 0.0f || device.isMoved ("cutoff"));
    const float now = isMoving ? device.meter (0) : 0.0f;
    if (now == cutoffNow) return;
    for (float hz : { cutoffNow, now }) if (hz > 0.0f) repaint (juce::roundToInt (xOf (hz)) - 9, 0, 18, getHeight());
    cutoffNow = now;
}

juce::Range<double> FilterCurve::reach() const
{
    const double cutoff = value ("cutoff"), env = value ("envAmount") / 12.0, lfo = value ("lfoAmount") / 12.0;
    return { cutoff * std::exp2 (juce::jmin (0.0, env) - lfo), cutoff * std::exp2 (juce::jmax (0.0, env) + lfo) };
}

std::vector<DeviceDisplay::Handle> FilterCurve::handles() const
{
    const auto place = axis();
    const float height = (float) getHeight() - 28.0f, x = xOf (value ("cutoff")), low = (float) getHeight() - 26.0f;
    std::vector<Handle> result { { "Cutoff and resonance", { x, 14.0f + height * (1.0f - value ("resonance") * 0.01f) },
                                   { "cutoff", [place] (float at) { return place.frequencyAt (at); } },
                                   { "resonance", [height] (float y) { return 100.0 * (1.0 - (y - 14.0f) / height); } } } };

    // Once the cutoff moves, how far it goes is set where it ends. An octave is as wide everywhere.
    const float octave = place.xOf (2.0 * FrequencyAxis::lowest);
    const auto add = [&] (const char* name, const char* id, double octaves, float y)
    {
        const float exact = x + octave * (float) octaves;
        result.push_back ({ name, { juce::jlimit (9.0f, (float) getWidth() - 9.0f, exact), y }, { id, [=] (float at) { return 12.0 * (at - x) / octave; } }, {}, false, false, juce::Point<float> { exact, y } });
    };
    if (value ("envAmount") != 0.0f) add ("Follows loudness", "envAmount", value ("envAmount") / 12.0, low);
    if (value ("lfoAmount") > 0.0f)  add ("Moves by itself", "lfoAmount", value ("lfoAmount") / 12.0, low - 22.0f);
    return result;
}

void FilterCurve::drawGround (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (PixelGrid (g).across (0.0f, (float) getHeight() * 0.4f, (float) getWidth()));
}

void FilterCurve::drawShape (juce::Graphics& g)
{
    const auto accent = device.color();
    if (const auto span = reach(); span.getLength() > 0.0)
    {
        const float from = xOf (span.getStart()), to = xOf (span.getEnd()), middle = xOf (value ("cutoff"));
        juce::ColourGradient light (color::modulation.withAlpha (0.05f), from, 0.0f, color::modulation.withAlpha (0.05f), juce::jmax (from + 1.0f, to), 0.0f, false);
        light.addColour (juce::jlimit (0.01, 0.99, (double) ((middle - from) / juce::jmax (1.0f, to - from))), color::modulation.withAlpha (0.17f));
        g.setGradientFill (light);
        g.fillRect (from, 0.0f, to - from, (float) getHeight());

        const float x = xOf (value ("cutoff")), low = (float) getHeight() - 26.0f;
        g.setColour (color::modulation.withAlpha (0.8f));
        for (auto& h : handles()) if (h.y.id.empty()) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (x, h.at.x), h.at.y - 0.75f, juce::jmax (x, h.at.x), h.at.y + 0.75f));
        g.setColour (color::modulation.withAlpha (0.35f));
        g.fillRect (x - 0.5f, low - 22.0f, 1.0f, 22.0f);
    }
    drawLitCurve (g, line, accent, 0.0f, (float) getHeight());
}

void FilterCurve::draw (juce::Graphics& g)
{
    if (cutoffNow <= 0.0f) return;
    const float x = xOf (cutoffNow);
    g.setGradientFill (juce::ColourGradient::horizontal (color::modulation.withAlpha (0.0f), x - 8.0f, color::modulation.withAlpha (0.30f), x));
    g.fillRect (x - 8.0f, 0.0f, 8.0f, (float) getHeight());
    g.setColour (color::modulation);
    g.fillRect (x - 0.75f, 0.0f, 1.5f, (float) getHeight());
}
}
