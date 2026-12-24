#include "HeatedWave.h"
#include "dsp/devices/EffectFrame.h"
#include <algorithm>
#include <cmath>

namespace daw::ui
{
HeatedWave::HeatedWave (ShownDevice& d)
    : DeviceDisplay (d), waves ([&d] { auto* source = d.processor<dsp::HasWaves>(); return source != nullptr ? &source->waveTap() : nullptr; })
{
    keepLayers (0.26f);
}

float HeatedWave::peakOf (const std::vector<float>& wave)
{
    float peak = 0.0f;
    for (float v : wave) peak = juce::jmax (peak, std::abs (v));
    return peak;
}

void HeatedWave::resized()
{
    DeviceDisplay::resized();
    buildPaths();
}

void HeatedWave::valuesChanged()
{
    model.follow (device);
    if (! isLive) showTone();
}

/** A low note with some overtone, as loud as most sounds are. */
void HeatedWave::showTone()
{
    std::vector<float> tone (settling + shownSamples);
    for (std::size_t i = 0; i < tone.size(); ++i)
    {
        const float turn = juce::MathConstants<float>::twoPi * ((float) i - (float) settling) / (float) shownSamples;
        tone[i] = 0.62f * std::sin (turn * 2.5f) + 0.16f * std::sin (turn * 7.5f + 0.7f);
    }
    work (std::move (tone));
}

void HeatedWave::work (std::vector<float> input)
{
    before.assign (input.begin() + (std::ptrdiff_t) settling, input.end());
    model.process (input);
    after.assign (input.begin() + (std::ptrdiff_t) settling, input.end());
    buildPaths();
    repaint();
}

bool HeatedWave::isDense() const
{
    // How often it goes all the way from the ceiling to the other side.
    float way = 0.0f;
    for (std::size_t i = 1; i < after.size(); ++i) way += std::abs (after[i] - after[i - 1]);
    return way > 60.0f * juce::jmax (0.05f, ceiling());
}

juce::RectangleList<float> HeatedWave::barsOf (const std::vector<float>& wave) const
{
    constexpr float step = 2.0f;
    const auto yOf = [this] (float v) { return middle() - juce::jlimit (-SaturatorModel::tallest, SaturatorModel::tallest, v) * unit(); };
    const int columns = juce::roundToInt ((float) getWidth() / step);
    juce::RectangleList<float> bars;
    bars.ensureStorageAllocated (columns);
    for (int c = 0; c < columns; ++c)
    {
        // Each begins with the last of the one before, so that they are joined.
        const auto from = (std::size_t) c * (wave.size() - 1) / (std::size_t) columns, to = juce::jmin (wave.size() - 1, (std::size_t) (c + 1) * (wave.size() - 1) / (std::size_t) columns);
        float low = wave[from], high = wave[from];
        for (auto i = from; i <= to; ++i) { low = juce::jmin (low, wave[i]); high = juce::jmax (high, wave[i]); }
        bars.addWithoutMerging (juce::Rectangle<float>::leftTopRightBottom ((float) c * step, yOf (high) - 1.0f, (float) (c + 1) * step, yOf (low) + 1.0f));
    }
    return bars;
}

void HeatedWave::buildPaths()
{
    beforeLine.clear();
    afterLine.clear();
    afterBody.clear();
    beforeBars.clear();
    afterBars.clear();
    if (before.empty() || getWidth() <= 0) return;
    if (isDense())
    {
        beforeBars = barsOf (before);
        afterBars = barsOf (after);
        return;
    }

    const auto line = [&] (juce::Path& p, const std::vector<float>& wave)
    {
        const std::size_t step = 3;
        for (std::size_t i = 0; i < wave.size(); i += step)
        {
            const juce::Point<float> at { (float) i / (float) (wave.size() - 1) * (float) getWidth(), middle() - juce::jlimit (-SaturatorModel::tallest, SaturatorModel::tallest, wave[i]) * unit() };
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        p.lineTo ((float) getWidth(), middle() - juce::jlimit (-SaturatorModel::tallest, SaturatorModel::tallest, wave.back()) * unit());
    };
    line (beforeLine, before);
    line (afterLine, after);
    afterBody = afterLine;
    afterBody.lineTo ((float) getWidth(), middle());
    afterBody.lineTo (0.0f, middle());
    afterBody.closeSubPath();
}

/** Takes what came in, and shows it from where it rises through the middle, so that a steady tone stands still. */
bool HeatedWave::listen()
{
    const auto frames = waves.take();
    if (frames.empty()) return false;

    constexpr std::size_t most = 4 * shownSamples;
    for (auto& f : frames) heard.push_back (f.left);
    if (heard.size() > most) heard.erase (heard.begin(), heard.end() - (std::ptrdiff_t) most);
    constexpr std::size_t needed = settling + shownSamples;
    if (heard.size() < needed + 1) return false;

    std::size_t start = heard.size() - needed;
    for (std::size_t i = start; i > 0; --i)
        if (heard[i + settling - 1] <= 0.0f && heard[i + settling] > 0.0f) { start = i; break; }
    work ({ heard.begin() + (std::ptrdiff_t) start, heard.begin() + (std::ptrdiff_t) (start + needed) });
    return true;
}

void HeatedWave::refresh()
{
    const bool shouldBeLive = device.workspace.transport.isPlaying();
    DeviceDisplay::refresh();
    if (shouldBeLive && listen()) isLive = true;
    if (! shouldBeLive && std::exchange (isLive, false))
    {
        heard.clear();
        showTone();
    }
}

std::vector<DeviceDisplay::Handle> HeatedWave::handles() const
{
    const float mid = middle(), one = unit(), reach = mid - 14.0f;
    return { { "Ceiling", { (float) getWidth() * 0.5f, mid - ceiling() * one }, {}, { "ceiling", [=] (float y) { return (double) juce::Decibels::gainToDecibels (juce::jmax (0.01f, (mid - y) / one)); } }, false, true },
             { "Drive", { 14.0f, mid - value ("drive") / 48.0f * reach }, {}, { "drive", [=] (float y) { return 48.0 * (mid - y) / reach; } } } };
}

void HeatedWave::drawShape (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight(), mid = middle(), edge = ceiling() * unit();
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff130d08), 0.0f, juce::Colour (0xff1c120a), height));
    g.fillAll();
    juce::ColourGradient warmth (device.color().withAlpha (0.20f), width * 0.5f, mid, device.color().withAlpha (0.0f), width * 0.95f, mid, true);
    g.setGradientFill (warmth);
    g.fillAll();

    const PixelGrid grid (g);
    const auto red = juce::Colour (0xffff461e);
    g.setGradientFill (juce::ColourGradient::vertical (red.withAlpha (0.02f), 0.0f, red.withAlpha (0.30f), mid - edge));
    g.fillRect (0.0f, 0.0f, width, mid - edge);
    g.setGradientFill (juce::ColourGradient::vertical (red.withAlpha (0.30f), mid + edge, red.withAlpha (0.02f), height));
    g.fillRect (0.0f, mid + edge, width, height - mid - edge);
    g.setColour (juce::Colour (0xffffbe78).withAlpha (0.35f));
    for (float y : { mid - edge, mid + edge }) g.fillRect (grid.across (0.0f, y, width));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (grid.across (0.0f, mid, width));

    if (! hasLabels) return;
    g.setColour (juce::Colour (0xffc9ccd0));
    drawText (g, "Before", TextStyle::small, { 10, getHeight() - 18, 44, 14 });
    g.setColour (device.color().interpolatedWith (juce::Colours::white, 0.2f));
    drawText (g, "After", TextStyle::small, { 54, getHeight() - 18, 44, 14 });
    g.setColour (juce::Colour (0xffffbe78));
    drawText (g, "Ceiling", TextStyle::small, { getWidth() - 60, juce::jmax (2, juce::roundToInt (mid - edge) - 17), 50, 14 }, juce::Justification::centredRight);
}

void HeatedWave::draw (juce::Graphics& g)
{
    const float mid = middle(), edge = juce::jmax (6.0f, ceiling() * unit());
    const juce::Colour hot { 0xfffff1c9 }, warm { 0xffffb347 }, ember { 0xffff7a2e };

    juce::ColourGradient body (juce::Colour (0xffffaa3c).withAlpha (0.55f), 0.0f, mid - edge, juce::Colour (0xffffaa3c).withAlpha (0.55f), 0.0f, mid + edge, false);
    body.addColour (0.5, juce::Colour (0xffff5a1e).withAlpha (0.05f));
    g.setGradientFill (body);
    g.fillPath (afterBody);

    g.setColour (juce::Colours::white.withAlpha (0.38f));
    g.strokePath (beforeLine, juce::PathStrokeType (1.3f));

    juce::ColourGradient heat (hot, 0.0f, mid - edge, hot, 0.0f, mid + edge, false);
    heat.addColour (0.14, warm);
    heat.addColour (0.5, ember);
    heat.addColour (0.86, warm);
    if (afterBars.isEmpty())
    {
        g.setColour (juce::Colour (0xffff7828).withAlpha (0.16f));
        g.strokePath (afterLine, juce::PathStrokeType (8.0f));
    }
    g.setGradientFill (heat);
    g.strokePath (afterLine, juce::PathStrokeType (2.4f));
    g.fillRectList (afterBars);
    g.setColour (juce::Colour (0xff1c120a).withAlpha (0.35f));
    g.fillRectList (beforeBars);                            // within the other, so as a shade on it

    if (currentHandle() != "Ceiling") return;
    g.setColour (color::select);
    for (float y : { mid - ceiling() * unit(), mid + ceiling() * unit() }) g.fillRect (0.0f, y - 1.0f, (float) getWidth(), 2.0f);
}

//==============================================================================
void SaturatorCurve::refresh()
{
    DeviceDisplay::refresh();
    const float now = device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, 1.0f, juce::Decibels::decibelsToGain (device.meter (0))) : 0.0f;
    if (std::abs (now - level) < 0.004f) return;
    level = now;
    repaint();
}

void SaturatorCurve::valuesChanged()
{
    model.follow (device);
    output = model.curve();
}

juce::Point<float> SaturatorCurve::placeOf (float in, float out) const
{
    const float half = side() * 0.5f;
    return { (float) getWidth() * 0.5f + in * half, (float) getHeight() * 0.5f - juce::jlimit (-SaturatorModel::tallest, SaturatorModel::tallest, out) * half / SaturatorModel::tallest };
}

std::vector<DeviceDisplay::Handle> SaturatorCurve::handles() const
{
    const float half = (float) getHeight() * 0.5f, inside = side() * 0.5f / SaturatorModel::tallest, center = (float) getWidth() * 0.5f, across = side() * 0.5f * 0.96f;
    return { { "Ceiling", { placeOf (1.0f, 0.0f).x, half - juce::Decibels::decibelsToGain (value ("ceiling")) * inside }, {}, { "ceiling", [=] (float y) { return (double) juce::Decibels::gainToDecibels (juce::jmax (0.01f, (half - y) / inside)); } } },
             { "Drive", { center + across * (1.0f - value ("drive") / 48.0f), half }, { "drive", [=] (float x) { return 48.0 * (1.0 - (x - center) / across); } }, {} } };
}

void SaturatorCurve::drawShape (juce::Graphics& g)
{
    const auto left = placeOf (-1.0f, 0.0f), right = placeOf (1.0f, 0.0f), top = placeOf (0.0f, SaturatorModel::tallest), bottom = placeOf (0.0f, -SaturatorModel::tallest);
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (grid.across (left.x, left.y, right.x - left.x));
    g.fillRect (grid.down (top.x, top.y, bottom.y - top.y));
    g.drawLine ({ placeOf (-1.0f, -1.0f), placeOf (1.0f, 1.0f) }, 1.0f);

    juce::Path line;
    for (int i = 0; i < SaturatorModel::points; ++i)
    {
        const auto p = placeOf (SaturatorModel::inputAt (i), output[(std::size_t) i]);
        if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
    }
    drawLitCurve (g, line, device.color(), 0.0f, 0.0f, false);

    if (getWidth() < 140) return;
    g.setColour (color::text3);
    drawText (g, "In", TextStyle::small, { juce::jmin (getWidth() - 26, juce::roundToInt (right.x) + 6), getHeight() / 2 - 7, 20, 14 });
    drawText (g, "Out", TextStyle::small, { getWidth() / 2 + 6, 5, 30, 14 });
}

void SaturatorCurve::draw (juce::Graphics& g)
{
    if (level < 0.01f) return;
    const int point = juce::jlimit (0, SaturatorModel::points - 1, juce::roundToInt (std::acos (-level) / juce::MathConstants<float>::pi * (float) SaturatorModel::points));
    drawHandle (g, placeOf (level, output[(std::size_t) point]), juce::Colours::white, 8.0f);
}
}
