#include "ResonanceView.h"
#include "dsp/devices/resonance/ResonanceDevice.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void ResonanceDisplay::connect (bool shouldListen)
{
    // Undo can replace a device, and the tap of the old one went with it.
    auto* suppressor = device.processor<dsp::ResonanceDevice>();
    auto* existing = suppressor != nullptr ? &suppressor->waveTap() : nullptr;
    if (tap == existing && tap != nullptr && ! shouldListen) tap->setActive (false);
    tap = shouldListen ? existing : nullptr;
    if (tap != nullptr && ! tap->isActive()) tap->setActive (true);
}

bool ResonanceDisplay::read()
{
    if (tap == nullptr) return false;
    if (const double rate = device.sampleRate(); std::exchange (analyzedRate, rate) != rate)
        for (auto& a : analyzers) a.prepare (rate);

    frames.resize (4096);
    bool hasNew = false;

    while (const auto count = tap->take (frames))
    {
        single.resize (count);
        for (std::size_t side = 0; side < 2; ++side)
        {
            for (std::size_t i = 0; i < count; ++i) { const float x = side == 0 ? frames[i].left : frames[i].right; single[i] = { x, x }; }
            analyzers[side].push (single);
        }
        hasNew = true;
        if (count < frames.size()) break;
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

bool ResonanceDisplay::readCuts()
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

void ResonanceDisplay::refresh()
{
    connect (true);
    const bool hasSpectrum = read(), hasCuts = readCuts();
    if (hasSpectrum || hasCuts) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> ResonanceDisplay::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float middle = (float) getHeight() * 0.5f, reach = middle - 24.0f;
    const auto at = [axis] (float x) { return axis.frequencyAt (x); };
    return { { "From", { axis.xOf (value ("lowEdge")), 0.0f }, { "lowEdge", at }, {}, true },
             { "To", { juce::jmin ((float) getWidth() - 1.0f, axis.xOf (value ("highEdge"))), 0.0f }, { "highEdge", at }, {}, true },
             { "Focus", { axis.xOf (value ("focusFreq")), middle - reach * value ("focus") * 0.01f }, { "focusFreq", at }, { "focus", [=] (float y) { return 100.0 * (middle - y) / reach; } } } };
}

juce::Path ResonanceDisplay::lineOf (const Levels& levels) const
{
    const FrequencyAxis axis { (float) getWidth() };
    juce::Path path;
    for (int i = 0; i < numBins; ++i)
    {
        const juce::Point<float> p { axis.xOf (dsp::SpectrumAnalyzer::frequencyOf (i)), (float) getHeight() * juce::jlimit (0.0f, 1.0f, levels[(std::size_t) i] / floor) };
        if (i == 0) path.startNewSubPath (p);
        else        path.lineTo (p);
    }
    return path;
}

void ResonanceDisplay::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight();

    // Where it leaves the sound alone.
    g.setColour (color::panel.withAlpha (0.55f));
    g.fillRect (0.0f, 0.0f, axis.xOf (value ("lowEdge")), height);
    const float end = axis.xOf (value ("highEdge"));
    g.fillRect (end, 0.0f, (float) getWidth() - end, height);

    g.setColour (color::outlineHover);
    g.strokePath (lineOf (before), juce::PathStrokeType (1.0f));
    drawCurve (g, lineOf (after), device.color(), 0.0f, height);

    juce::Path taken;
    taken.startNewSubPath (0.0f, 0.0f);
    for (int i = 0; i < numBins; ++i) taken.lineTo (axis.xOf (dsp::SpectrumAnalyzer::frequencyOf (i)), cutY (cuts[(std::size_t) i]));
    taken.lineTo ((float) getWidth(), 0.0f);
    taken.closeSubPath();
    g.setColour (color::meterMid.withAlpha (0.55f));
    g.fillPath (taken);
    g.setColour (color::meterMid);
    g.strokePath (taken, juce::PathStrokeType (1.0f));

    const auto text = getLocalBounds().reduced (6, 4).removeFromBottom (14).translated (0, -14);
    drawText (g, "Taken away: up to " + decibelText (*std::max_element (cuts.begin(), cuts.end())) + " dB", TextStyle::small, text);
    g.setColour (color::text2);
    drawText (g, device.isOn ("removed") ? "You hear only what is taken away" : "", TextStyle::small, text, juce::Justification::centredRight);
}

//==============================================================================
ResonanceView::ResonanceView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (display);
    addAndMakeVisible (sidechain);
    addKnobs ({ { "depth", "Depth" }, { "tolerance", "Tolerance" }, { "maxCut", "At most" }, { "attack", "Attack" }, { "release", "Release" },
                { "lowEdge", "From" }, { "highEdge", "To" }, { "focusFreq", "Focus" }, { "focus", "Harder" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("detail", "Detail");
    addSwitch ("removed", "Hear only what is removed");
}

void ResonanceView::refresh()
{
    DeviceView::refresh();
    display.refresh();
    sidechain.refresh();
    setUsed ("focusFreq", device.value ("focus") != 0.0f);
}

void ResonanceView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (200).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "depth", "tolerance", "maxCut", "attack", "release", "mix", "output" });
    area.removeFromBottom (8);
    display.setBounds (area);

    addHeading ("Where it works", right.removeFromTop (headingHeight));
    auto row = right.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (row, { "lowEdge", "highEdge", "focusFreq" });
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight).withWidth (66), { "focus" });
    right.removeFromTop (8);
    place ("detail", right.removeFromTop (size::controlHeight).withWidth (150));
    right.removeFromTop (10);
    place ("removed", right.removeFromTop (size::controlHeight).withWidth (176));
    sidechain.setBounds (right.removeFromBottom (size::controlHeight));
}
}
