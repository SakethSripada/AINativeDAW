#include "MultibandGraph.h"
#include "dsp/devices/multiband/MultibandDevice.h"
#include "ui/devices/eq/EqGraph.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::multiband;

MultibandGraph::MultibandGraph (ShownDevice& d)
    : DeviceDisplay (d), waves ([&d] { auto* source = d.processor<dsp::HasWaves>(); return source != nullptr ? &source->waveTap() : nullptr; })
{
    keepLayers (0.08f);
    levels.fill (quietest);
    spectrum.fill (quietest);
}

std::string MultibandGraph::idOf (int band, std::string_view parameter)     { return "b" + std::to_string (band + 1) + "." + std::string (parameter); }
juce::Colour MultibandGraph::colorOf (int band)                             { return EqGraph::colorOf (band); }

juce::Range<float> MultibandGraph::columnOf (int band) const
{
    const float left = band == 0 ? 0.0f : axis().xOf (splits[(std::size_t) band - 1]);
    const float right = band == numBands() - 1 ? (float) getWidth() : axis().xOf (splits[(std::size_t) band]);
    return { juce::jlimit (0.0f, (float) getWidth(), left), juce::jlimit (left, (float) getWidth(), right) };
}

void MultibandGraph::valuesChanged()
{
    std::array<float, numParameters> values {};
    for (std::size_t i = 0; i < splits.size(); ++i) values[indexOf (Global::split1) + i] = value ("split" + std::to_string (i + 1));
    splits = splitsFrom (values, numBands());
}

bool MultibandGraph::readSpectrum()
{
    if (const double rate = device.sampleRate(); std::exchange (analyzedRate, rate) != rate) analyzer.prepare (rate);
    const auto frames = waves.take();
    output.assign (frames.begin(), frames.end());
    for (auto& f : output) f.left = f.right;
    if (! output.empty()) analyzer.push (output);

    // When playback stops nothing arrives, so the line falls by itself instead of staying.
    const auto now = analyzer.levels();
    bool hasMoved = false;
    for (std::size_t i = 0; i < spectrum.size(); ++i)
    {
        const float next = juce::jmax (quietest, output.empty() ? spectrum[i] - 1.5f : now[i]);
        hasMoved = hasMoved || std::abs (next - spectrum[i]) > 0.1f;
        spectrum[i] = next;
    }
    return hasMoved;
}

void MultibandGraph::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    bool hasMoved = readSpectrum();

    for (int b = 0; b < numBands(); ++b)
    {
        const auto i = (std::size_t) b;
        const float level = isPlaying ? juce::jmax (quietest, device.meter (levelMeterOf (b))) : quietest;
        const float change = isPlaying ? device.meter (gainMeterOf (b)) : 0.0f;
        hasMoved = hasMoved || std::abs (level - levels[i]) > 0.2f || std::abs (change - changes[i]) > 0.1f;
        levels[i] = level;
        changes[i] = change;
    }

    if (hasMoved) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> MultibandGraph::handles() const
{
    std::vector<Handle> result;
    const auto levelAt = [this] (float y) { return (double) (y / (float) getHeight() * quietest); };
    const auto frequencyAt = [this] (float x) { return axis().frequencyAt (x); };
    const int band = currentBand();
    const float middle = columnOf (band).getStart() + 0.5f * columnOf (band).getLength();

    result.push_back ({ "Threshold", { middle, yOf (value (idOf (band, "threshold"))) }, {}, { idOf (band, "threshold"), levelAt } });
    if (isLow (band)) result.push_back ({ "Low threshold", { middle, yOf (value (idOf (band, "lowThreshold"))) }, {}, { idOf (band, "lowThreshold"), levelAt } });

    for (int i = 0; i < numBands() - 1; ++i)
        result.push_back ({ "Split " + juce::String (i + 1), { axis().xOf (splits[(std::size_t) i]), 0.0f }, { "split" + std::to_string (i + 1), frequencyAt }, {}, true });

    return result;
}

void MultibandGraph::press (const juce::MouseEvent& e)
{
    const int before = currentBand();
    for (int b = 0; b < numBands(); ++b)
        if (columnOf (b).contains (e.position.x)) current = b;

    if (currentBand() == before) return;
    renewShape();
    if (onBandChosen) onBandChosen();
}

void MultibandGraph::drawGround (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const PixelGrid grid (g);
    for (float db = -20.0f; db > quietest; db -= 20.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
        if (getHeight() < 170) continue;
        g.setColour (color::text3);
        drawText (g, juce::String (juce::roundToInt (db)), TextStyle::small, { getWidth() - 34, juce::roundToInt (yOf (db)) + 1, 26, 13 }, juce::Justification::centredRight);
    }
}

void MultibandGraph::drawShape (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (int b = 0; b < numBands(); ++b)
    {
        const auto column = columnOf (b);
        const auto tint = colorOf (b);
        const bool isOff = device.isOn (idOf (b, "mute")), isCurrent = b == currentBand();
        const auto area = juce::Rectangle<float>::leftTopRightBottom (column.getStart(), 0.0f, column.getEnd(), (float) getHeight());

        // The chosen band stands in its light. Between its thresholds nothing is changed.
        if (isCurrent)
        {
            g.setGradientFill (juce::ColourGradient::vertical (tint.withAlpha (0.20f), 0.0f, tint.withAlpha (0.05f), (float) getHeight()));
            g.fillRect (area);
        }
        g.setColour (tint.withAlpha (isOff ? 0.25f : isCurrent ? 1.0f : 0.7f));
        g.fillRect (area.withHeight (3.0f).reduced (1.0f, 0.0f));

        const auto threshold = [&] (std::string_view id, bool isUsed)
        {
            g.setColour (tint.withAlpha (isUsed && ! isOff ? 1.0f : 0.35f));
            g.fillRect (grid.across (column.getStart() + 3.0f, yOf (value (idOf (b, id))), column.getLength() - 6.0f));
        };
        const float ratio = value (idOf (b, "ratio"));
        threshold ("threshold", ratio > 1.0f);
        if (ratio > 1.0f && ! isOff)
        {
            g.setGradientFill (juce::ColourGradient::vertical (color::reduction.withAlpha (0.04f), 0.0f, color::reduction.withAlpha (0.13f), yOf (value (idOf (b, "threshold")))));
            g.fillRect (area.withTop (3.0f).withBottom (yOf (value (idOf (b, "threshold")))).reduced (3.0f, 0.0f));
        }
        if (isLow (b)) threshold ("lowThreshold", true);

        const auto name = juce::Rectangle<float> (column.getStart(), (float) getHeight() - 34.0f, column.getLength(), 16.0f).toNearestInt();
        if (name.getWidth() < 18) continue;
        const auto badge = juce::Rectangle<int> (16, 16).withCentre (name.getCentre());
        drawDot (g, badge.toFloat().getCentre(), 16.0f, isOff ? color::control : isCurrent ? tint : tint.withMultipliedAlpha (0.55f));
        g.setColour (isOff ? color::text3 : color::ink);
        drawText (g, juce::String (b + 1), TextStyle::smallStrong, badge, juce::Justification::centred);
    }
}

void MultibandGraph::draw (juce::Graphics& g)
{
    // The sound that goes out, in the color of each band.
    auto sound = spectrumPath (spectrum, (float) getWidth(), quietest, [this] (float db) { return yOf (db); });
    sound.lineTo (0.0f, (float) getHeight());
    sound.closeSubPath();
    for (int b = 0; b < numBands(); ++b)
    {
        const auto column = columnOf (b);
        const juce::Graphics::ScopedSaveState state (g);
        if (! g.reduceClipRegion (juce::Rectangle<float>::leftTopRightBottom (column.getStart(), 0.0f, column.getEnd(), (float) getHeight()).toNearestInt())) continue;
        g.setColour (colorOf (b).withAlpha (device.isOn (idOf (b, "mute")) ? 0.08f : 0.42f));
        g.fillPath (sound);
    }

    for (int b = 0; b < numBands(); ++b)
    {
        const auto column = columnOf (b);
        const auto i = (std::size_t) b;
        const auto tint = colorOf (b);
        const bool isOff = device.isOn (idOf (b, "mute"));

        // The level that comes in, and from it by how much it is moved.
        if (levels[i] > quietest && ! isOff)
        {
            const auto between = [&] (float from, float to) { return juce::Rectangle<float>::leftTopRightBottom (column.getStart() + 3.0f, yOf (from), column.getEnd() - 3.0f, yOf (to)); };
            g.setColour (tint.withAlpha (0.13f));
            g.fillRect (between (levels[i], quietest));
            g.setColour (changes[i] < 0.0f ? color::reduction.withAlpha (0.60f) : tint.withAlpha (0.70f));
            g.fillRect (changes[i] < 0.0f ? between (levels[i], levels[i] + changes[i]) : between (levels[i] + changes[i], levels[i]));
            g.setColour (color::select.withAlpha (0.8f));
            g.fillRect (between (levels[i] + changes[i], levels[i] + changes[i]).withHeight (1.5f));
        }

        const auto text = juce::Rectangle<float> (column.getStart(), 7.0f, column.getLength(), 14.0f).toNearestInt();
        if (text.getWidth() < 34) continue;
        g.setColour (isOff ? color::text3 : changes[i] < -0.05f ? color::reduction : color::text);
        drawText (g, isOff ? juce::String ("Muted") : std::abs (changes[i]) < 0.05f ? juce::String ("0.0") : (changes[i] > 0.0f ? "+" : "") + decibelText (changes[i]),
                  TextStyle::small, text, juce::Justification::centred);
    }
}
}
