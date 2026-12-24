#include "DynamicsViews.h"
#include "dsp/devices/deesser/DeesserParameters.h"
#include "dsp/devices/gate/GateDevice.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void GateCurve::refresh()
{
    const float input = device.workspace.transport.isPlaying() ? juce::jlimit (quietest, 0.0f, device.meter (dsp::GateDevice::inputMeter)) : quietest;
    if (std::abs (std::exchange (shownInput, input) - input) > 0.1f) repaint();
    DeviceDisplay::refresh();
}

float GateCurve::outputFor (float input) const
{
    const float threshold = value ("threshold"), range = value ("range"), ratio = value ("ratio");

    switch (device.choice ("mode"))
    {
        case dsp::GateParameters::expander: return input - juce::jlimit (0.0f, range, (threshold - input) * (ratio - 1.0f));
        case dsp::GateParameters::upward:   return input + juce::jlimit (0.0f, value ("boost"), (input - threshold) * (ratio - 1.0f));
        default:                            return (input >= threshold) != device.isOn ("flip") ? input : input - range;
    }
}

std::vector<DeviceDisplay::Handle> GateCurve::handles() const
{
    const float threshold = value ("threshold");
    const auto levelAt = [this] (float x) { return (double) ((1.0f - x / (float) getWidth()) * quietest); };
    std::vector<Handle> result { { "Threshold", { xOf (threshold), yOf (threshold) }, { "threshold", levelAt }, {} } };

    if (device.choice ("mode") == dsp::GateParameters::gate && ! device.isOn ("flip"))
    {
        const float input = 0.5f * (threshold + quietest);
        const auto rangeAt = [this, input] (float y) { return (double) (input - y / (float) getHeight() * quietest); };
        result.push_back ({ "Range", { xOf (input), juce::jmin ((float) getHeight() - 5.0f, yOf (input - value ("range"))) }, {}, { "range", rangeAt } });
    }

    return result;
}

void GateCurve::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float db = -60.0f; db < 0.0f; db += 20.0f)
    {
        g.fillRect (grid.down (xOf (db), 0.0f, (float) getHeight()));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }

    // Between these two levels an open gate stays open.
    if (device.choice ("mode") == dsp::GateParameters::gate)
    {
        const float open = xOf (value ("threshold")), shut = juce::jmax (0.0f, xOf (value ("threshold") - value ("hysteresis")));
        g.setColour (color::lineSection);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (shut, 0.0f, open, (float) getHeight()));
    }

    g.setColour (color::outline);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, (float) getHeight(), (float) getWidth(), 0.0f }, dashes, 2);

    juce::Path line;
    for (int x = 0; x <= getWidth(); ++x)
    {
        const float y = yOf (outputFor ((1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y);
        else        line.lineTo ((float) x, y);
    }

    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
    if (shownInput > quietest) drawHandle (g, { xOf (shownInput), yOf (outputFor (shownInput)) }, color::on, 9.0f);
}

//==============================================================================
GateView::GateView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &curve, &waves, &sidechain }) addAndMakeVisible (c);
    addKnobs ({ { "threshold", "Threshold" }, { "hysteresis", "Hysteresis" }, { "ratio", "Ratio" }, { "range", "Range" }, { "boost", "Boost" }, { "attack", "Attack" }, { "hold", "Hold" }, { "release", "Release" },
                { "mix", "Mix" }, { "output", "Output" }, { "sidechainLowCut", "Low cut" }, { "sidechainHighCut", "High cut" } });
    addChoice ("mode");
    addChoice ("trigger", "Opens to");
    addChoice ("lookahead", "Lookahead");
    addSwitch ("flip", "Flip");
    addSwitch ("sidechainListen", "Listen");
}

void GateView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    waves.refresh();
    sidechain.refresh();

    using P = dsp::GateParameters;
    const bool isGate = device.choice ("mode") == P::gate, usesLevel = ! isGate || device.choice ("trigger") != P::notes;
    for (auto* id : { "trigger", "flip" }) setUsed (id, isGate);
    setUsed ("ratio", ! isGate);
    const bool isUpward = device.choice ("mode") == P::upward;
    control ("range").setVisible (! isUpward);
    control ("boost").setVisible (isUpward);
    setUsed ("threshold", usesLevel);
    setUsed ("hysteresis", isGate && usesLevel);
}

void GateView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (190).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    const auto knobs = area.removeFromBottom (ParameterKnob::cellHeight);
    placeKnobs (knobs, { "threshold", "hysteresis", "ratio", "range", "attack", "hold", "release" });
    placeKnobs (knobs, { "", "", "", "boost", "", "", "" });        // in the place of the range, of which only one is used
    area.removeFromBottom (8);
    curve.setBounds (area.removeFromLeft (juce::jmin (area.getHeight(), area.getWidth() / 2)));
    waves.setBounds (area.withTrimmedLeft (8));

    place ("mode", choices.removeFromLeft (120));
    choices.removeFromLeft (10);
    place ("flip", choices.removeFromRight (48));
    choices.removeFromRight (10);
    place ("trigger", choices.removeFromLeft (150));
    choices.removeFromLeft (10);
    place ("lookahead", choices.removeFromLeft (140));

    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight).withWidth (126), { "mix", "output" });
    right.removeFromTop (6);
    addHeading ("Sidechain", right.removeFromTop (headingHeight));
    auto filters = right.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (filters.withWidth (126), { "sidechainLowCut", "sidechainHighCut" });
    place ("sidechainListen", filters.withTrimmedLeft (134).withSize (56, size::controlHeight).translated (0, 7));
    sidechain.setBounds (right.removeFromBottom (size::controlHeight));
}

//==============================================================================
TransientView::TransientView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (waves);
    addKnobs ({ { "attackAmount", "Attack" }, { "sustainAmount", "Sustain" }, { "speed", "Speed" }, { "split", "Split" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("focus", "Shapes");
    addChoice ("lookahead", "Lookahead");
    addSwitch ("softClip", "Soft clip");
}

void TransientView::refresh()
{
    DeviceView::refresh();
    waves.refresh();
    setUsed ("split", device.choice ("focus") != 0);
}

void TransientView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "attackAmount", "sustainAmount", "speed", "split", "mix", "output" });
    area.removeFromBottom (8);
    waves.setBounds (area);

    place ("softClip", choices.removeFromRight (74));
    choices.removeFromRight (10);
    place ("focus", choices.removeFromLeft (160));
    choices.removeFromLeft (10);
    place ("lookahead", choices.removeFromLeft (150));
}

//==============================================================================
namespace
{
constexpr double lowestShown = 1000.0;      // of a de-esser, whose highs end where the other axes end
}

float DeesserCurve::xOf (double hz) const
{
    return (float) getWidth() * (float) (std::log (hz / lowestShown) / std::log (FrequencyAxis::highest / lowestShown));
}

void DeesserCurve::refresh()
{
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
    const float low = xOf (value ("low")), high = juce::jmin ((float) getWidth() - 1.5f, xOf (value ("high")));

    std::vector<Handle> result { { "Threshold", { 8.0f, yOf (value ("threshold")) }, {}, { "threshold", levelAt } },
                                 { "Range", { 0.5f * (low + high), yOf (-value ("range")) }, {}, { "range", [levelAt] (float y) { return -levelAt (y); } } },
                                 { "Low", { low, 0.0f }, { "low", frequencyAt }, {}, true } };
    result.push_back ({ "High", { hasHigh ? high : (float) getWidth() - 1.5f, 0.0f }, { "high", frequencyAt }, {}, true });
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

void DeesserCurve::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const float width = (float) getWidth(), height = (float) getHeight(), low = xOf (value ("low")), high = juce::jmin (width, xOf (value ("high")));
    g.setColour (color::lineBar);
    for (double hz : { 2000.0, 5000.0, 10000.0 }) g.fillRect (grid.down (xOf (hz), 0.0f, height));
    for (float db = -6.0f; db > deepest; db -= 6.0f) g.fillRect (grid.across (0.0f, yOf (db), width));

    g.setColour (shownShare > value ("threshold") ? color::meterMid.withAlpha (0.25f) : color::thumb.withAlpha (0.4f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (low, yOf (shownShare), high, height));

    g.setColour (color::outlineHover);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, yOf (value ("threshold")), width, yOf (value ("threshold")) }, dashes, 2);

    g.setColour (color::text3);
    for (auto [hz, name] : { std::pair { 2000.0, "2k" }, std::pair { 5000.0, "5k" }, std::pair { 10000.0, "10k" } })
        drawText (g, name, TextStyle::small, { juce::roundToInt (xOf (hz)) + 4, getHeight() - 16, 30, 14 });

    g.setColour (color::outlineHover);
    g.strokePath (pathFor (value ("range")), juce::PathStrokeType (1.0f));
    drawLitCurve (g, pathFor (shownReduction), device.color(), 0.0f, height, false);
}

//==============================================================================
DeesserView::DeesserView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (curve);
    addAndMakeVisible (waves);
    addKnobs ({ { "threshold", "Threshold" }, { "range", "Range" }, { "low", "Low" }, { "high", "High" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("mode");
    addChoice ("lookahead", "Lookahead");
    addSwitch ("listen", "Listen");
}

void DeesserView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    waves.refresh();
}

void DeesserView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "threshold", "range", "low", "high", "mix", "output" });
    area.removeFromBottom (8);
    curve.setBounds (area.removeFromLeft ((area.getWidth() - 8) / 2));
    waves.setBounds (area.withTrimmedLeft (8));

    place ("listen", choices.removeFromRight (60));
    choices.removeFromRight (10);
    place ("mode", choices.removeFromLeft (130));
    choices.removeFromLeft (10);
    place ("lookahead", choices.removeFromLeft (150));
}

//==============================================================================
float ClipperWaves::ceilingHeight() const
{
    const float matched = isMatched() ? value ("input") : 0.0f;
    return heightOf (juce::Decibels::decibelsToGain (value ("ceiling") - matched) * outputGain());
}

std::vector<DeviceDisplay::Handle> ClipperWaves::handles() const
{
    const float full = heightOf (outputGain() * juce::Decibels::decibelsToGain (isMatched() ? -value ("input") : 0.0f));
    const auto ceilingAt = [this, full] (float y) { return (double) juce::Decibels::gainToDecibels (juce::jmax (0.001f, (middle() - y) / full)); };
    return { { "Ceiling", { (float) getWidth() - 8.0f, juce::jmax (0.0f, middle() - ceilingHeight()) }, {}, { "ceiling", ceilingAt } } };
}

void ClipperWaves::draw (juce::Graphics& g)
{
    WaveHistory::draw (g);
    const PixelGrid grid (g);
    g.setColour (color::on.withAlpha (0.6f));
    for (float side : { -1.0f, 1.0f }) g.fillRect (grid.across (0.0f, middle() + side * ceilingHeight(), (float) getWidth()));
}

ClipperView::ClipperView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (waves);
    addKnobs ({ { "input", "Input" }, { "ceiling", "Ceiling" }, { "knee", "Knee" }, { "link", "Link" }, { "lowSplit", "Low split" }, { "highSplit", "High split" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("bands", "Bands");
    addChoice ("quality", "Oversampling");
    addSwitch ("levelMatch", "Level match");
    addSwitch ("strict", "Strict");
}

void ClipperView::refresh()
{
    DeviceView::refresh();
    waves.refresh();
    setUsed ("lowSplit", device.choice ("bands") > 0);
    setUsed ("highSplit", device.choice ("bands") > 1);
}

void ClipperView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "input", "ceiling", "knee", "link", "lowSplit", "highSplit", "mix", "output" });
    area.removeFromBottom (8);
    waves.setBounds (area);

    place ("strict", choices.removeFromRight (56));
    choices.removeFromRight (10);
    place ("levelMatch", choices.removeFromRight (86));
    choices.removeFromRight (10);
    place ("bands", choices.removeFromLeft (100));
    choices.removeFromLeft (10);
    place ("quality", choices.removeFromLeft (150));
}
}
