#include "WaveHistory.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
WaveHistory::WaveHistory (ShownDevice& d, Options o)
    : DeviceDisplay (d), options (o), waves ([&d] { auto* source = d.processor<dsp::HasWaves>(); return source != nullptr ? &source->waveTap() : nullptr; })
{
}

void WaveHistory::resized()
{
    DeviceDisplay::resized();
    const auto count = (std::size_t) juce::jmax (1, juce::roundToInt ((float) getWidth() / columnWidth));
    if (columns.empty()) quietColumns = (int) count;
    keepNewest (columns, next, count);
}

/** False if nothing is left to see, so that a silent device draws nothing. */
bool WaveHistory::finishColumn()
{
    constexpr float silent = 0.0005f;
    const float before = current.before.peak(), after = current.after.peak();
    quietColumns = before < silent && after < silent ? quietColumns + 1 : 0;

    if (options.reductionMeter) current.change = -device.meter (*options.reductionMeter);
    else if (before >= silent)  current.change = juce::Decibels::gainToDecibels (after / before, -100.0f);

    const bool isWorthShowing = quietColumns <= (int) columns.size();
    if (isWorthShowing)
    {
        columns[next] = current;
        next = (next + 1) % columns.size();
    }

    current = {};
    numInColumn = 0;
    return isWorthShowing;
}

bool WaveHistory::read()
{
    if (columns.empty()) return false;

    const int perColumn = juce::jmax (1, juce::roundToInt (device.sampleRate() * seconds / (double) columns.size()));
    const float gain = inputGain();
    bool hasNew = false;

    for (auto& frame : waves.take())
    {
        current.before.add (frame.left * gain);
        current.after.add (frame.right);
        if (++numInColumn >= perColumn) hasNew = finishColumn() || hasNew;
    }

    return hasNew;
}

void WaveHistory::refresh()
{
    if (read()) repaint();
    DeviceDisplay::refresh();
}

float WaveHistory::change() const
{
    float most = 0.0f;
    for (auto& c : columns) if (std::abs (c.change) > std::abs (most)) most = c.change;
    return juce::jlimit (-options.mostDb, options.mostDb, most);
}

void WaveHistory::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight();
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    g.fillRect (grid.across (0.0f, middle(), width));

    juce::RectangleList<float> before, after;
    before.ensureStorageAllocated ((int) columns.size());
    after.ensureStorageAllocated ((int) columns.size());
    juce::Path line;
    const float zero = options.goesBothWays ? middle() : 2.0f, perDb = (options.goesBothWays ? middle() : height) / options.mostDb;

    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto& c = columns[(next + i) % columns.size()];
        const float x = (float) i * columnWidth;
        const auto bar = [&] (const Range& r)
        {
            const float top = juce::jmax (0.0f, middle() - heightOf (r.high)), bottom = juce::jmin (height, middle() - heightOf (r.low));
            return juce::Rectangle<float> (x, top, columnWidth, juce::jmax (0.0f, bottom - top));
        };
        // What was there before only shows above and below what is left, so only that is filled.
        const bool isLeft = c.after.peak() > 0.002f;
        const auto left = bar (c.after);
        if (isLeft) after.addWithoutMerging (left);
        if (c.before.peak() > 0.002f)
        {
            const auto was = bar (c.before);
            if (! isLeft) before.addWithoutMerging (was);
            else
            {
                if (was.getY() < left.getY()) before.addWithoutMerging (was.withBottom (left.getY()));
                if (was.getBottom() > left.getBottom()) before.addWithoutMerging (was.withTop (left.getBottom()));
            }
        }

        const float y = zero - juce::jlimit (-options.mostDb, options.mostDb, c.change) * perDb;
        if (i == 0) line.startNewSubPath (x, y);
        else        line.lineTo (x + 0.5f * columnWidth, y);
    }

    g.setColour (options.beforeColor);
    g.fillRectList (before);
    g.setColour (device.color().withMultipliedAlpha (0.8f));
    g.fillRectList (after);
    g.setColour (options.lineColor);
    g.strokePath (line, juce::PathStrokeType (1.25f));

    const auto text = getLocalBounds().reduced (6, 4).removeFromBottom (14);
    g.setColour (color::text2);
    drawText (g, options.title, TextStyle::small, text);
    g.setColour (color::text);
    const float shown = change();
    drawText (g, (std::abs (shown) < 0.05f ? juce::String ("0.0") : (shown > 0 ? "+" : "") + decibelText (shown)) + " dB", TextStyle::small, text, juce::Justification::centredRight);
}
}
