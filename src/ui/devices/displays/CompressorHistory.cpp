#include "CompressorHistory.h"
#include "dsp/dynamics/GainComputer.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
enum Meter { reductionMeter, inputMeter, outputMeter };

/** A small dark field behind words that stand on a drawing. */
void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area)
{
    fillRounded (g, area.toFloat(), juce::Colour (0xb80c0d0f), size::radiusItem);
    g.setColour (color::select);
    drawText (g, text, TextStyle::small, area, juce::Justification::centred);
}
}

float compressedLevel (const ShownDevice& d, float input)
{
    const float over = dsp::amountOver (input, d.value ("threshold"), d.value ("knee"));
    return input - juce::jmin (d.value ("range"), over * dsp::reductionSlope (d.value ("ratio")));
}

CompressorHistory::CompressorHistory (ShownDevice& d, CompressorBehavior b) : DeviceDisplay (d), behavior (b)       { keepLayers (0.10f); }

CompressorBehavior CompressorHistory::usual()
{
    return { compressedLevel, [] (const ShownDevice& d) { return d.value ("attack"); }, [] (const ShownDevice& d) { return d.value ("release"); } };
}

void CompressorHistory::resized()
{
    DeviceDisplay::resized();
    const auto count = (std::size_t) juce::jmax (2, getWidth() / (int) step + 1);
    if (hasPlayed)
    {
        // The newest stay at the right edge while the page changes.
        std::vector<Point> kept (count);
        for (std::size_t i = 0; i < juce::jmin (count, points.size()); ++i) kept[count - 1 - i] = points[(next + points.size() - 1 - i) % points.size()];
        points = std::move (kept);
        next = 0;
    }
    else
    {
        points.assign (count, {});
        next = 0;
        makeExample();
    }
}

/** Two bars of kick, snare and hat, through a compressor as simple as can be. */
void CompressorHistory::makeExample()
{
    const float milliseconds = 2000.0f / (float) points.size();
    const float attack = 1.0f - std::exp (-milliseconds / juce::jmax (1.0f, behavior.attack (device))), release = 1.0f - std::exp (-milliseconds / juce::jmax (1.0f, behavior.release (device)));
    const float makeup = value ("makeup");
    float reduction = 0.0f;

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const float beat = 4.0f * (float) i / (float) points.size();
        const auto hit = [beat] (float every, float from, float peak, float fall) { return peak - fall * std::fmod (beat + every - from, every); };
        const float input = juce::jmax (quietest, hit (2.0f, 0.0f, -4.0f, 46.0f), juce::jmax (hit (2.0f, 1.0f, -8.0f, 52.0f), hit (0.5f, 0.0f, -26.0f, 60.0f)));
        const float wanted = input - behavior.outputFor (device, input);
        reduction += (wanted - reduction) * (wanted > reduction ? attack : release);
        points[(next + i) % points.size()] = { input, input - reduction + makeup, reduction };
    }
}

void CompressorHistory::refresh()
{
    DeviceDisplay::refresh();

    // It stands still with the song, so that what was heard last can be looked at.
    if (! device.workspace.transport.isPlaying() || points.empty()) return;

    if (! std::exchange (hasPlayed, true)) points.assign (points.size(), {});
    points[next] = { device.meter (inputMeter), device.meter (outputMeter), device.meter (reductionMeter) };
    next = (next + 1) % points.size();
    repaint();
}

std::vector<DeviceDisplay::Handle> CompressorHistory::handles() const
{
    const auto levelAt = [this] (float y) { return (double) (loudest - y / floor() * (loudest - quietest)); };
    return { { "Threshold", { (float) getWidth() * 0.5f, yOf (value ("threshold")) }, {}, { "threshold", levelAt }, false, true } };
}

void CompressorHistory::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (float db = -48.0f; db <= 0.0f; db += 12.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (db == 0.0f ? 0.10f : 0.04f));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }

    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (grid.across (0.0f, floor(), (float) getWidth()));
    if (! hasLabels) return;

    auto words = getLocalBounds().withTop (getHeight() - 17).withTrimmedLeft (10);
    const auto add = [&] (const char* word, juce::Colour c)
    {
        g.setColour (c);
        drawText (g, word, TextStyle::small, words.removeFromLeft (juce::roundToInt (textWidth (word, TextStyle::small)) + 12));
    };
    add ("Before", juce::Colour (0xffc9ccd0));
    add ("After", device.color().interpolatedWith (juce::Colours::white, 0.2f));
    add ("Turned down", color::reduction);
}

void CompressorHistory::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), bottom = floor(), strength = hasPlayed ? 1.0f : 0.30f;
    const auto accent = device.color();

    // An outline and the area under it. The paths are kept, since this runs with every frame while a song plays.
    static thread_local juce::Path area, line;
    const auto trace = [&] (auto&& yAt, float base)
    {
        area.clear();
        line.clear();
        area.startNewSubPath (0.0f, base);
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const float x = juce::jmin (width, (float) i * step), y = yAt (points[(next + i) % points.size()]);
            area.lineTo (x, y);
            if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        area.lineTo (width, base);
        area.closeSubPath();
    };
    const auto fill = [&] (juce::Colour top, float topY, juce::Colour low, float lowY)
    {
        g.setGradientFill (juce::ColourGradient::vertical (top.withMultipliedAlpha (strength), topY, low.withMultipliedAlpha (strength), lowY));
        g.fillPath (area);
    };
    const auto levelY = [&] (float db) { return juce::jlimit (0.0f, bottom, yOf (db)); };

    trace ([&] (const Point& p) { return levelY (p.before); }, bottom);
    fill (juce::Colour (0x66e1e6eb), 0.0f, juce::Colour (0x1ae1e6eb), bottom);

    trace ([&] (const Point& p) { return levelY (p.after); }, bottom);
    fill (accent.interpolatedWith (juce::Colours::white, 0.05f), 0.0f, accent.interpolatedWith (juce::Colours::black, 0.55f), bottom);
    g.setColour (accent.interpolatedWith (juce::Colours::white, 0.35f).withMultipliedAlpha (strength));
    g.strokePath (line, juce::PathStrokeType (1.2f));

    // 24 decibels reach the floor, so that the first few can be seen well.
    trace ([&] (const Point& p) { return juce::jlimit (0.0f, bottom, p.reduction / 24.0f * bottom); }, 0.0f);
    fill (juce::Colour (0x2effa65c), 0.0f, juce::Colour (0x9eff9650), bottom * 0.5f);
    g.setColour (color::reduction.withMultipliedAlpha (strength));
    g.strokePath (line, juce::PathStrokeType (1.6f));

    const bool isHeld = currentHandle().isNotEmpty();
    const float y = yOf (value ("threshold"));
    g.setColour (isHeld ? color::select : color::select.withAlpha (0.85f));
    const PixelGrid grid (g);
    for (float x = 0.0f; x < width; x += 9.0f) g.fillRect (juce::Rectangle<float> (grid.x (x), grid.y (y), 5.0f, isHeld ? 2.0f : juce::jmax (1.0f, grid.line())));

    if (hasLabels || isHeld)
    {
        const auto& info = device.info (device.indexOf ("threshold"));
        const auto text = "Threshold " + parameterText (info, value ("threshold"));
        const int w = juce::roundToInt (textWidth (text, TextStyle::small)) + 12, at = juce::roundToInt (y);
        drawLabel (g, text, { getWidth() - w - 8, at - 21 < 4 ? at + 5 : at - 21, w, 16 });
    }

    if (! hasPlayed)
    {
        const juce::String text ("Play to see your sound");
        const int w = juce::roundToInt (textWidth (text, TextStyle::small)) + 16;
        drawLabel (g, text, juce::Rectangle<int> (w, 16).withCentre ({ getWidth() / 2, juce::roundToInt (bottom * 0.80f) }));
    }
}
}
