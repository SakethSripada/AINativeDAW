#include "ResonancePicture.h"
#include "dsp/devices/resonance/ResonanceDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
ResonancePicture::ResonancePicture (ShownDevice& d)
    : DeviceDisplay (d), waves ([&d] { auto* suppressor = d.processor<dsp::ResonanceDevice>(); return suppressor != nullptr ? &suppressor->waveTap() : nullptr; })
{
    keepLayers (0.12f);
    before.fill (floor);
    after.fill (floor);
}

bool ResonancePicture::read()
{
    if (const double rate = device.sampleRate(); std::exchange (analyzedRate, rate) != rate)
        for (auto& a : analyzers) a.prepare (rate);

    const auto frames = waves.take();
    const bool hasNew = ! frames.empty();
    single.resize (frames.size());
    for (std::size_t side = 0; side < 2; ++side)
    {
        for (std::size_t i = 0; i < frames.size(); ++i) { const float x = side == 0 ? frames[i].left : frames[i].right; single[i] = { x, x }; }
        if (hasNew) analyzers[side].push (single);
    }

    // When playback stops nothing arrives, so the lines fall by themselves instead of staying.
    bool hasMoved = false;
    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& levels = side == 0 ? before : after;
        const auto now = analyzers[side].levels();
        for (std::size_t i = 0; i < levels.size(); ++i)
        {
            const float next = juce::jmax (floor, hasNew ? now[i] : levels[i] - 1.5f);
            hasMoved = hasMoved || std::abs (next - levels[i]) > 0.1f;
            levels[i] = next;
        }
    }
    return hasMoved;
}

bool ResonancePicture::readCuts()
{
    const auto* suppressor = device.processor<dsp::ResonanceDevice>();
    if (suppressor == nullptr) return false;
    bool hasMoved = false;
    for (int i = 0; i < numBins; ++i)
    {
        const float now = suppressor->reduction (i);
        hasMoved = hasMoved || std::abs (now - cuts[(std::size_t) i]) > 0.05f;
        cuts[(std::size_t) i] = now;
    }
    return hasMoved;
}

void ResonancePicture::refresh()
{
    const bool hasSpectrum = read(), hasCuts = readCuts();
    if (hasSpectrum || hasCuts) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> ResonancePicture::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const auto at = [axis] (float x) { return axis.frequencyAt (x); };
    const float low = axis.xOf (value ("lowEdge")), high = axis.xOf (value ("highEdge")), middle = focusY (0.0f), reach = middle - focusY (100.0f);
    return { { "From", { juce::jmax (5.0f, low), 0.0f }, { "lowEdge", at }, {}, true, false, juce::Point<float> { low, 0.0f } },
             { "To", { juce::jmin ((float) getWidth() - 5.0f, high), 0.0f }, { "highEdge", at }, {}, true, false, juce::Point<float> { high, 0.0f } },
             { "Focus", { axis.xOf (value ("focusFreq")), focusY (value ("focus")) }, { "focusFreq", at }, { "focus", [=] (float y) { return 100.0 * (middle - y) / reach; } } } };
}

void ResonancePicture::drawGround (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
}

void ResonancePicture::drawShape (juce::Graphics& g)
{
    const FrequencyAxis axis { (float) getWidth() };

    // How hard it works at each frequency, around a line that means as set.
    std::array<float, dsp::ResonanceParameters::count> values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);
    juce::Path weight;
    for (float x = 0.0f; x <= (float) getWidth(); x += 2.0f)
    {
        const float y = focusY (100.0f * (dsp::ResonanceParameters::weightAt (values, axis.frequencyAt (x)) - 1.0f));
        if (x == 0.0f) weight.startNewSubPath (x, y); else weight.lineTo (x, y);
    }
    auto field = weight;
    field.lineTo ((float) getWidth(), focusY (0.0f));
    field.lineTo (0.0f, focusY (0.0f));
    field.closeSubPath();
    g.setColour (color::select.withAlpha (0.10f));
    g.fillPath (field);
    if (hasLabels)
    {
        g.setColour (color::text2);
        drawText (g, "How hard it works", TextStyle::small, { juce::roundToInt (juce::jmax (10.0f, axis.xOf (value ("lowEdge")) + 14.0f)), juce::roundToInt (focusY (0.0f)) - 18, 120, 14 });
    }
    g.setColour (color::select.withAlpha (0.55f));
    g.strokePath (weight, juce::PathStrokeType (1.1f));

    // Where it leaves the sound alone.
    g.setColour (juce::Colours::black.withAlpha (0.38f));
    g.fillRect (0.0f, 0.0f, axis.xOf (value ("lowEdge")), (float) getHeight());
    const float end = axis.xOf (value ("highEdge"));
    g.fillRect (end, 0.0f, (float) getWidth() - end, (float) getHeight());
}

void ResonancePicture::draw (juce::Graphics& g)
{
    const float low = bottom(), width = (float) getWidth();
    const auto levelY = [this] (float db) { return yOf (db); };
    auto sound = spectrumPath (after, width, after.back(), levelY);
    const auto original = spectrumPath (before, width, before.back(), levelY);

    g.setColour (juce::Colours::white.withAlpha (0.30f));
    g.strokePath (original, juce::PathStrokeType (1.0f));
    const auto line = sound;
    sound.lineTo (width, low);
    sound.lineTo (0.0f, low);
    sound.closeSubPath();
    g.setGradientFill (juce::ColourGradient::vertical (device.color().withAlpha (0.55f), 0.0f, device.color().withAlpha (0.08f), low));
    g.fillPath (sound);
    g.setColour (device.color());
    g.strokePath (line, juce::PathStrokeType (1.3f));

    const float most = mostTaken();
    if (most > 0.05f)
    {
        auto taken = spectrumPath (cuts, width, 0.0f, [this] (float db) { return cutY (db); });
        const auto edge = taken;
        taken.lineTo (width, 0.0f);
        taken.lineTo (0.0f, 0.0f);
        taken.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (color::reduction.withAlpha (0.20f), 0.0f, color::reduction.withAlpha (0.75f), low * 0.5f));
        g.fillPath (taken);
        g.setColour (color::reduction);
        g.strokePath (edge, juce::PathStrokeType (1.4f));
    }

    if (! hasLabels && ! device.isOn ("removed")) return;
    const auto text = getLocalBounds().reduced (10, 0).withTop (22).withHeight (14);
    g.setColour (color::reduction);
    if (device.isOn ("removed"))    drawText (g, "You hear only what is taken away", TextStyle::smallStrong, text);
    else if (most > 0.05f)          drawText (g, "Taken away: up to " + decibelText (most) + " dB", TextStyle::small, text);
}
}
