#include "DeesserCurve.h"
#include "dsp/devices/deesser/DeesserDevice.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"
#include <complex>

namespace daw::ui
{
namespace
{
constexpr double lowestShown = 1000.0;      // of a de-esser, whose highs end where the other axes end
}

float DeesserCurve::xOf (double hz) const
{
    return (float) getWidth() * (float) (std::log (hz / lowestShown) / std::log (FrequencyAxis::highest / lowestShown));
}

bool DeesserCurve::isSpectral() const                       { return device.choice ("mode") == dsp::DeesserParameters::spectral; }

bool DeesserCurve::readTones()
{
    static_assert (std::tuple_size_v<decltype (tones)> == dsp::DeesserDevice::numTones);
    const auto* deesser = device.processor<dsp::DeesserDevice>();
    const bool isPlaying = device.workspace.transport.isPlaying() && isSpectral() && deesser != nullptr;
    bool hasMoved = false;
    for (std::size_t i = 0; i < tones.size(); ++i)
    {
        // They come and go too fast to be seen, so each falls slowly.
        const float now = juce::jmax (isPlaying ? deesser->toneCut (i) : 0.0f, tones[i] * 0.88f - 0.02f, 0.0f);
        hasMoved = hasMoved || std::abs (std::exchange (tones[i], now) - now) > 0.02f;
    }
    return hasMoved;
}

juce::Path DeesserCurve::pathOfTones() const
{
    juce::Path path;
    path.startNewSubPath (0.0f, yOf (-tones.front()));
    for (std::size_t i = 1; i < tones.size(); ++i) path.lineTo (xOf (dsp::DeesserDevice::toneHz (i)), yOf (-tones[i]));
    return path;
}

void DeesserCurve::refresh()
{
    if (readTones()) repaint();
    const bool isPlaying = device.workspace.transport.isPlaying();
    const float reduction = isPlaying ? device.meter (0) : 0.0f, share = isPlaying ? device.meter (3) : -60.0f;

    if (std::abs (share - shownShare) > 0.2f || std::abs (reduction - shownReduction) > 0.1f)
    {
        shownShare = share;
        shownReduction = reduction;
        repaint();
    }

    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> DeesserCurve::handles() const
{
    const auto frequencyAt = [this] (float x) { return lowestShown * std::pow (FrequencyAxis::highest / lowestShown, (double) x / getWidth()); };
    const auto levelAt = [this] (float y) { return (double) ((y - 6.0f) / ((float) getHeight() - 6.0f) * deepest); };
    const bool hasHigh = value ("high") < 20000.0f || device.choice ("mode") == dsp::DeesserParameters::band;
    const float low = xOf (value ("low")), high = juce::jmin ((float) getWidth() - 5.0f, xOf (value ("high")));

    std::vector<Handle> result { { "Threshold", { (float) getWidth() * 0.5f, yOf (value ("threshold")) }, {}, { "threshold", levelAt }, false, true },
                                 { "Range", { 0.5f * (low + high), yOf (-value ("range")) }, {}, { "range", [levelAt] (float y) { return -levelAt (y); } } },
                                 { "Low", { low, 0.0f }, { "low", frequencyAt }, {}, true } };
    result.push_back ({ "High", { hasHigh ? high : (float) getWidth() - 5.0f, 0.0f }, { "high", frequencyAt }, {}, true, false, juce::Point<float> { xOf (value ("high")), 0.0f } });
    return result;
}

/** The filter that the device would use for so many decibels. */
juce::Path DeesserCurve::pathFor (float reduction) const
{
    using P = dsp::DeesserParameters;
    const double a = std::pow (10.0, -reduction / 40.0), low = value ("low"), high = juce::jmax ((double) value ("high"), low * P::narrowest);
    const double center = std::sqrt (low * high), k = P::bandWidth * (high - low) / center;

    const auto decibelsAt = [&] (double hz)
    {
        const int mode = device.choice ("mode");
        if (mode == P::whole) return -(double) reduction;

        // Any tone between the edges, each up to this much.
        if (mode == P::spectral)
        {
            const auto within = [] (double octaves) { return juce::jlimit (0.0, 1.0, octaves * 3.0 + 0.5); };
            return -(double) reduction * within (std::log2 (hz / low)) * (high >= 20000.0 ? 1.0 : within (std::log2 (high / hz)));
        }

        const std::complex<double> s (0.0, hz / (mode == P::shelf ? low * P::shelfCorner * std::sqrt (a) : center));
        constexpr double flat = juce::MathConstants<double>::sqrt2;
        const auto gain = mode == P::shelf ? (a * a * s * s + flat * a * s + 1.0) / (s * s + flat * s + 1.0)
                                           : (s * s + k * a * s + 1.0) / (s * s + k / a * s + 1.0);
        return 20.0 * std::log10 (std::abs (gain));
    };

    juce::Path path;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        const float y = yOf ((float) decibelsAt (lowestShown * std::pow (FrequencyAxis::highest / lowestShown, (double) x / getWidth())));
        if (x == 0) path.startNewSubPath (0.0f, y);
        else        path.lineTo ((float) x, y);
    }
    return path;
}

void DeesserCurve::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (double hz : { 2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 8000.0, 10000.0, 15000.0 })
    {
        g.setColour (juce::Colours::white.withAlpha (hz == 2000.0 || hz == 5000.0 || hz == 10000.0 ? 0.08f : 0.035f));
        g.fillRect (grid.down (xOf (hz), 0.0f, (float) getHeight()));
    }
    for (float db = -6.0f; db > deepest; db -= 6.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
        g.setColour (color::text3);
        if (hasLabels) drawText (g, juce::String (juce::roundToInt (db)), TextStyle::small, { getWidth() - 40, juce::roundToInt (yOf (db)) + 1, 30, 13 }, juce::Justification::centredRight);
    }

    g.setColour (color::text3);
    for (auto [hz, name] : { std::pair { 2000.0, "2k" }, std::pair { 5000.0, "5k" }, std::pair { 10000.0, "10k" } })
        drawText (g, name, TextStyle::small, { juce::roundToInt (xOf (hz)) + 4, getHeight() - 16, 30, 14 });
}

void DeesserCurve::drawShape (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight(), low = xOf (value ("low")), high = juce::jmin (width, xOf (value ("high")));
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillRect (0.0f, 0.0f, low, height);
    g.fillRect (high, 0.0f, width - high, height);

    auto most = pathFor (value ("range"));
    g.setColour (device.color());
    g.strokePath (most, juce::PathStrokeType (1.4f));
    most.lineTo (width, 0.0f);
    most.lineTo (0.0f, 0.0f);
    most.closeSubPath();
    g.setColour (device.color().withAlpha (0.10f));
    g.fillPath (most);

    g.setColour (color::select.withAlpha (0.8f));
    const float threshold = yOf (value ("threshold"));
    const PixelGrid grid (g);
    for (float x = 0.0f; x < width; x += 9.0f) g.fillRect (juce::Rectangle<float> (grid.x (x), grid.y (threshold), 5.0f, juce::jmax (1.0f, grid.line())));
    if (! hasLabels) return;
    drawText (g, "Threshold " + parameterText (device.info (device.indexOf ("threshold")), value ("threshold")), TextStyle::small, { 10, juce::roundToInt (threshold) - 17, 130, 14 });
}

void DeesserCurve::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight(), low = xOf (value ("low")), high = juce::jmin (width, xOf (value ("high")));
    const bool isOver = shownShare > value ("threshold");
    if (const float top = yOf (shownShare); top < height)
    {
        // In gray whatever it does, since orange is what is taken away.
        const juce::Colour tint (0xffd5d8dc);
        g.setGradientFill (juce::ColourGradient::vertical (tint.withAlpha (isOver ? 0.34f : 0.20f), top, tint.withAlpha (0.04f), height));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (low, top, high, height));
        g.setColour (tint);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (low, top, high, top + 1.5f));
    }

    if (const float most = isSpectral() ? mostOfTones() : shownReduction; most > 0.05f)
    {
        auto taken = isSpectral() ? pathOfTones() : pathFor (shownReduction);
        const auto edge = taken;
        taken.lineTo (width, 0.0f);
        taken.lineTo (0.0f, 0.0f);
        taken.closeSubPath();
        g.setColour (color::reduction.withAlpha (0.45f));
        g.fillPath (taken);
        g.setColour (color::reduction);
        g.strokePath (edge, juce::PathStrokeType (1.6f));
    }

    if (! hasLabels) return;
    const auto line = getLocalBounds().reduced (10, 0).withTop (getHeight() - 32).withHeight (14).withTrimmedRight (30);
    g.setColour (isOver ? color::reduction : color::text2);
    drawText (g, isOver ? "Hiss over the threshold" : "Share of hiss", TextStyle::small, line, juce::Justification::centredRight);
}
}
