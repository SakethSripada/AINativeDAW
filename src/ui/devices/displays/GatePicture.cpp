#include "GatePicture.h"
#include "dsp/devices/gate/GateDevice.h"
#include "ui/devices/displays/Ring.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace daw::ui
{
using Parameters = dsp::GateParameters;

float gatedLevel (const ShownDevice& d, float input)
{
    const float threshold = d.value ("threshold"), range = d.value ("range"), ratio = d.value ("ratio");
    switch (d.choice ("mode"))
    {
        case Parameters::expander: return input - juce::jlimit (0.0f, range, (threshold - input) * (ratio - 1.0f));
        case Parameters::upward:   return input + juce::jlimit (0.0f, d.value ("boost"), (input - threshold) * (ratio - 1.0f));
        default:                   return (input >= threshold) != d.isOn ("flip") ? input : input - range;
    }
}

void GateHistory::resized()
{
    DeviceDisplay::resized();
    keepNewest (points, next, (std::size_t) juce::jmax (2, juce::roundToInt ((float) getWidth() / step) + 1));
    if (! hasPlayed) makeExample();
}

/** Two bars of hits that ring out in some noise, through a gate as simple as can be. */
void GateHistory::makeExample()
{
    const float milliseconds = 4000.0f / (float) points.size();
    const float opening = 1.0f - std::exp (-milliseconds / juce::jmax (0.5f, value ("attack"))), closing = 1.0f - std::exp (-milliseconds / juce::jmax (0.5f, value ("release")));
    const bool isGate = device.choice ("mode") == Parameters::gate, isFlipped = device.isOn ("flip");
    float change = 0.0f, sinceLoud = 1.0e6f;
    bool open = false;

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const float beat = 8.0f * (float) i / (float) points.size();
        const auto hit = [beat] (float every, float from, float peak, float fall) { return peak - fall * std::fmod (beat + every - from, every); };
        const float noise = -58.0f + 3.0f * std::sin ((float) i * 1.7f) * std::sin ((float) i * 0.37f);
        const float input = juce::jmax (noise, hit (2.0f, 0.0f, -6.0f, 48.0f), hit (2.0f, 1.0f, -12.0f, 60.0f), hit (4.0f, 2.5f, -20.0f, 50.0f));

        float wanted = 0.0f;
        if (isGate)
        {
            open = input >= value ("threshold") - (open ? value ("hysteresis") : 0.0f);
            sinceLoud = open ? 0.0f : sinceLoud + milliseconds;
            wanted = (open || sinceLoud < value ("hold")) != isFlipped ? 0.0f : -value ("range");
        }
        else wanted = gatedLevel (device, input) - input;

        change += (wanted - change) * (wanted > change ? opening : closing);
        points[(next + i) % points.size()] = { input, input + change };
    }
}

float GateHistory::shareOpen() const
{
    return points.empty() ? 0.0f : (float) std::ranges::count_if (points, isOpen) / (float) points.size();
}

void GateHistory::refresh()
{
    DeviceDisplay::refresh();
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, passed = juce::jlimit (0.0, 0.25, now - std::exchange (lastTime, now));

    // It stands still with the song, so that what was heard last can be looked at.
    if (! device.workspace.transport.isPlaying() || points.empty()) return;
    if (! std::exchange (hasPlayed, true)) points.assign (points.size(), {});

    const float reduced = device.meter (dsp::GateDevice::gainReductionMeter);
    column.input = juce::jmax (column.input, device.meter (dsp::GateDevice::inputMeter));
    column.output = juce::jmax (column.output, column.input - reduced);
    held = juce::jmax (reduced, held * (float) std::exp (-1.8 * passed) - (float) passed);
    bool isDone = false;
    for (sinceColumn += passed; sinceColumn >= columnTime; sinceColumn -= columnTime)
    {
        points[next] = column;
        next = (next + 1) % points.size();
        isDone = true;
    }
    if (isDone) column = {};
    repaint();
}

std::vector<DeviceDisplay::Handle> GateHistory::handles() const
{
    if (device.choice ("mode") == Parameters::gate && device.choice ("trigger") == Parameters::notes) return {};
    const float middle = (float) getWidth() * 0.5f, height = bottom() - top;
    std::vector<Handle> result { { "Threshold", { middle, yOf (value ("threshold")) }, {}, { "threshold", [=] (float y) { return (double) ((y - top) / height * quietest); } }, false, true } };
    if (device.choice ("mode") == Parameters::gate)
    {
        const float shut = value ("threshold") - value ("hysteresis");
        result.push_back ({ "Hysteresis", { middle, yOf (shut) }, {}, { "hysteresis", [=, threshold = value ("threshold")] (float y) { return (double) (threshold - (y - top) / height * quietest); } }, false, true, juce::Point<float> { middle, top + shut / quietest * height } });
    }
    return result;
}

void GateHistory::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (float db = -60.0f; db <= 0.0f; db += 20.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (db == 0.0f ? 0.10f : 0.04f));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }
    if (! hasLabels) return;
    auto words = getLocalBounds().withTop (getHeight() - 17).withTrimmedLeft (10);
    const auto add = [&] (const char* word, juce::Colour c)
    {
        g.setColour (c);
        drawText (g, word, TextStyle::small, words.removeFromLeft (juce::roundToInt (textWidth (word, TextStyle::small)) + 12));
    };
    add ("Comes in", juce::Colour (0xffc9ccd0));
    add ("Let out", device.color().interpolatedWith (juce::Colours::white, 0.2f));
}

void GateHistory::draw (juce::Graphics& g)
{
    const float low = bottom(), strength = hasPlayed ? 1.0f : 0.45f, width = (float) getWidth();
    const auto accent = device.color();
    juce::RectangleList<float> in, out, edge, open;
    for (auto* l : { &in, &out, &edge }) l->ensureStorageAllocated ((int) points.size());
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[(next + i) % points.size()];
        const float x = (float) i * step;
        if (p.input > quietest)  in.addWithoutMerging ({ x, yOf (p.input), step, low - yOf (p.input) });
        if (p.output > quietest) out.addWithoutMerging ({ x, yOf (p.output), step, low - yOf (p.output) });
        if (p.output > quietest) edge.addWithoutMerging ({ x, yOf (p.output), step, 1.5f });
        if (isOpen (p))          open.addWithoutMerging ({ x, 3.0f, step, 3.0f });
    }
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xffe1e6eb).withAlpha (0.30f * strength), top, juce::Colour (0xffe1e6eb).withAlpha (0.10f * strength), low));
    g.fillRectList (in);
    g.setGradientFill (juce::ColourGradient::vertical (accent.withAlpha (0.85f * strength), top, accent.withAlpha (0.25f * strength), low));
    g.fillRectList (out);
    g.setColour (accent.interpolatedWith (juce::Colours::white, 0.35f).withMultipliedAlpha (strength));
    g.fillRectList (edge);
    g.setColour (accent.withMultipliedAlpha (hasPlayed ? 1.0f : 0.6f));
    g.fillRectList (open);

    const PixelGrid grid (g);
    const auto current = currentHandle();
    for (auto& h : handles())
    {
        const bool isMain = h.name == "Threshold", isHeld = h.name == current;
        g.setColour (color::select.withAlpha (isHeld ? 1.0f : isMain ? 0.85f : 0.45f));
        for (float x = 0.0f; x < width; x += isMain ? width : 9.0f) g.fillRect (juce::Rectangle<float> (grid.x (x), grid.y (h.at.y), isMain ? width : 5.0f, isHeld ? 2.0f : juce::jmax (1.0f, grid.line())));
        if (! hasLabels && ! isHeld) continue;

        const auto text = (isMain ? "Opens at " : "Shuts at ") + decibelText (isMain ? value ("threshold") : value ("threshold") - value ("hysteresis")) + " dB";
        const int w = juce::roundToInt (textWidth (text, TextStyle::small)) + 12, y = juce::roundToInt (h.at.y);
        const juce::Rectangle<int> label (getWidth() - w - 8, juce::jlimit (8, juce::roundToInt (low) - 18, isMain ? y - 20 : y + 5), w, 16);
        fillRounded (g, label.toFloat(), juce::Colour (0xb80c0d0f), size::radiusItem);
        g.setColour (color::select);
        drawText (g, text, TextStyle::small, label, juce::Justification::centred);
    }

    const auto text = hasPlayed ? (held >= 0.05f ? decibelText (-held) + " dB" : juce::String()) : juce::String ("Play to see your sound");
    if (text.isEmpty()) return;
    const int w = juce::roundToInt (textWidth (text, TextStyle::small)) + 14;
    const juce::Rectangle<int> label (8, 12, w, 17);
    fillRounded (g, label.toFloat(), juce::Colour (0xd00c0d0f), size::radiusItem);
    g.setColour (hasPlayed ? color::reduction : color::select);
    drawText (g, text, TextStyle::small, label, juce::Justification::centred);
}

//==============================================================================
void GateCurve::refresh()
{
    DeviceDisplay::refresh();
    const float input = device.workspace.transport.isPlaying() ? juce::jlimit (quietest, 0.0f, device.meter (dsp::GateDevice::inputMeter)) : quietest;
    if (std::abs (input - shownInput) <= 0.1f) return;
    shownInput = input;
    repaint();
}

std::vector<DeviceDisplay::Handle> GateCurve::handles() const
{
    const float threshold = value ("threshold");
    const auto levelAt = [this] (float x) { return (double) ((1.0f - x / (float) getWidth()) * quietest); };
    std::vector<Handle> result { { "Threshold", { xOf (threshold), yOf (threshold) }, { "threshold", levelAt }, {} } };

    if (device.choice ("mode") == Parameters::gate && ! device.isOn ("flip"))
    {
        const float input = 0.5f * (threshold + quietest), height = (float) getHeight(), exact = (input - value ("range")) / quietest * height;
        result.push_back ({ "Range", { xOf (input), juce::jmin (height - 8.0f, exact) }, {}, { "range", [=] (float y) { return (double) (input - y / height * quietest); } }, false, false, juce::Point<float> { xOf (input), exact } });
    }
    return result;
}

void GateCurve::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    for (float db = -60.0f; db < 0.0f; db += 20.0f)
    {
        g.fillRect (grid.down (xOf (db), 0.0f, (float) getHeight()));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawLine (0.0f, (float) getHeight(), (float) getWidth(), 0.0f, 1.0f);
}

void GateCurve::drawShape (juce::Graphics& g)
{
    // Between these two levels an open gate stays open.
    if (device.choice ("mode") == Parameters::gate)
    {
        const float open = xOf (value ("threshold")), shut = juce::jmax (0.0f, xOf (value ("threshold") - value ("hysteresis")));
        g.setColour (device.color().withAlpha (0.12f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (shut, 0.0f, open, (float) getHeight()));
    }

    juce::Path line;
    for (int x = 0; x <= getWidth(); ++x)
    {
        const float y = yOf (gatedLevel (device, (1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y); else line.lineTo ((float) x, y);
    }
    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}

void GateCurve::draw (juce::Graphics& g)
{
    if (shownInput > quietest) drawHandle (g, { xOf (shownInput), yOf (gatedLevel (device, shownInput)) }, color::on, 9.0f);
}
}
