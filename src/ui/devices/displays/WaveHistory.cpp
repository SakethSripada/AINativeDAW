#include "WaveHistory.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void WaveHistory::connect (bool shouldListen)
{
    // Undo can replace a device, and the tap of the old one went with it.
    auto* waves = device.processor<dsp::HasWaves>();
    auto* existing = waves != nullptr ? &waves->waveTap() : nullptr;
    if (tap == existing && tap != nullptr && ! shouldListen) tap->setActive (false);
    tap = shouldListen ? existing : nullptr;
    if (tap != nullptr && ! tap->isActive()) tap->setActive (true);
}

void WaveHistory::resized()
{
    DeviceDisplay::resized();
    columns.assign ((std::size_t) juce::jmax (1, juce::roundToInt ((float) getWidth() / columnWidth)), {});
    next = 0;
    numInColumn = 0;
    quietColumns = (int) columns.size();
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
    if (tap == nullptr || columns.empty()) return false;

    const int perColumn = juce::jmax (1, juce::roundToInt (device.sampleRate() * seconds / (double) columns.size()));
    const float gain = inputGain();
    bool hasNew = false;
    frames.resize (4096);

    while (const auto count = tap->take (frames))
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            current.before.add (frames[i].left * gain);
            current.after.add (frames[i].right);
            if (++numInColumn >= perColumn) hasNew = finishColumn() || hasNew;
        }

        if (count < frames.size()) break;
    }

    return hasNew;
}

void WaveHistory::refresh()
{
    connect (true);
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
    g.setColour (colour::lineBar);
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
        if (c.before.peak() > 0.002f) before.addWithoutMerging (bar (c.before));
        if (c.after.peak() > 0.002f) after.addWithoutMerging (bar (c.after));

        const float y = zero - juce::jlimit (-options.mostDb, options.mostDb, c.change) * perDb;
        if (i == 0) line.startNewSubPath (x, y);
        else        line.lineTo (x + 0.5f * columnWidth, y);
    }

    g.setColour (colour::thumb);
    g.fillRectList (before);
    g.setColour (device.colour().withMultipliedAlpha (0.8f));
    g.fillRectList (after);
    g.setColour (colour::meterMid);
    g.strokePath (line, juce::PathStrokeType (1.25f));

    const auto text = getLocalBounds().reduced (6, 4).removeFromBottom (14);
    g.setColour (colour::text2);
    drawText (g, options.title, TextStyle::small, text);
    g.setColour (colour::text);
    const float shown = change();
    drawText (g, (std::abs (shown) < 0.05f ? juce::String ("0.0") : (shown > 0 ? "+" : "") + decibelText (shown)) + " dB", TextStyle::small, text, juce::Justification::centredRight);
}
}
