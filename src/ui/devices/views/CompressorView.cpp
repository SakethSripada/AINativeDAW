#include "CompressorView.h"
#include "dsp/devices/compressor/CompressorParameters.h"
#include "dsp/dynamics/GainComputer.h"

namespace daw::ui
{
float CompressorCurve::outputFor (float input) const
{
    const float over = dsp::amountOver (input, value ("threshold"), value ("knee"));
    return input - juce::jmin (value ("range"), over * dsp::reductionSlope (value ("ratio")));
}

void CompressorCurve::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    const float input = isPlaying ? juce::jlimit (quietest, 0.0f, device.meter (1)) : quietest, reduction = isPlaying ? device.meter (0) : 0.0f;

    if (std::abs (input - shownInput) > 0.1f || std::abs (reduction - shownReduction) > 0.1f)
    {
        const auto around = [this] { return juce::Rectangle<float> (12.0f, 12.0f).withCentre (dot()).getSmallestIntegerContainer(); };
        repaint (around());
        shownInput = input;
        shownReduction = reduction;
        repaint (around());
    }

    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> CompressorCurve::handles() const
{
    const float threshold = value ("threshold");
    const auto levelAt = [this] (float x) { return (double) ((1.0f - x / (float) getWidth()) * quietest); };

    // The end of the curve is where full scale comes out: between the threshold and no change at all.
    const auto ratioAt = [this, threshold] (float y)
    {
        const double out = juce::jlimit ((double) threshold, 0.0, (double) y / getHeight() * quietest);
        return out - threshold < 0.01 ? (double) dsp::CompressorParameters::infiniteRatio : -threshold / (out - threshold);
    };

    std::vector<Handle> result { { "Threshold", { xOf (threshold), yOf (outputFor (threshold)) }, { "threshold", levelAt }, {} } };
    if (threshold < -1.0f) result.push_back ({ "Ratio", { (float) getWidth() - 6.0f, juce::jmax (6.0f, yOf (outputFor (0.0f))) }, {}, { "ratio", ratioAt } });
    return result;
}

void CompressorCurve::draw (juce::Graphics& g)
{
    g.setColour (colour::line);
    for (float db = -50.0f; db < 0.0f; db += 10.0f)
    {
        g.fillRect (std::floor (xOf (db)), 0.0f, 1.0f, (float) getHeight());
        g.fillRect (0.0f, std::floor (yOf (db)), (float) getWidth(), 1.0f);
    }

    g.setColour (colour::outlineHover);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, (float) getHeight(), (float) getWidth(), 0.0f }, dashes, 2);

    juce::Path line;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        const float y = yOf (outputFor ((1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y);
        else        line.lineTo ((float) x, y);
    }

    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (2.0f));

    if (shownInput <= quietest) return;
    g.setColour (device.colour());
    g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (dot()));
}

//==============================================================================
CompressorView::CompressorView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &curve, &history, &sidechain }) addAndMakeVisible (c);
    addKnobs ({ { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "knee", "Knee" }, { "attack", "Attack" }, { "release", "Release" }, { "hold", "Hold" },
                { "makeup", "Makeup" }, { "range", "Range" }, { "mix", "Mix" }, { "output", "Output" }, { "stereoLink", "Link" }, { "detector", "Average" }, { "rmsTime", "Over" },
                { "sidechainLowCut", "Low cut" }, { "sidechainHighCut", "High cut" }, { "sidechainBellFreq", "Bell" }, { "sidechainBellGain", "Gain" }, { "sidechainBellQ", "Q" } });
    addChoice ("style");
    addChoice ("lookahead", "Lookahead");
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("autoMakeup", "Auto");
    addSwitch ("sidechainListen", "Listen");
}

void CompressorView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    history.refresh();
    sidechain.refresh();

    using Parameters = dsp::CompressorParameters;
    const int style = device.choice ("style");
    const bool hasDetector = style == Parameters::clean || style == Parameters::opto;
    setUsed ("detector", hasDetector);
    setUsed ("rmsTime", (hasDetector && device.value ("detector") > 0.0f) || style == Parameters::glue);
    for (auto* id : { "sidechainBellFreq", "sidechainBellQ" }) setUsed (id, device.value ("sidechainBellGain") != 0.0f);
}

void CompressorView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (310).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (16);

    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "threshold", "ratio", "knee", "attack", "release", "hold" });
    area.removeFromBottom (8);
    curve.setBounds (area.removeFromLeft (juce::jmin (area.getHeight(), area.getWidth() / 2)));
    history.setBounds (area.withTrimmedLeft (8));

    place ("style", choices.removeFromLeft (90));
    choices.removeFromLeft (10);
    place ("autoRelease", choices.removeFromRight (90));
    choices.removeFromRight (10);
    place ("lookahead", choices.removeFromLeft (150));

    auto first = right.removeFromTop (ParameterKnob::cellHeight);
    place ("autoMakeup", first.withTrimmedLeft (62).withSize (50, size::controlHeight).translated (0, 7));
    placeKnobs (first, { "makeup", "", "range", "mix", "output" });
    right.removeFromTop (6);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight).withWidth (186), { "stereoLink", "detector", "rmsTime" });
    right.removeFromTop (6);

    addHeading ("Sidechain", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "sidechainLowCut", "sidechainHighCut", "sidechainBellFreq", "sidechainBellGain", "sidechainBellQ" });
    auto source = right.removeFromBottom (size::controlHeight);
    place ("sidechainListen", source.removeFromRight (56));
    sidechain.setBounds (source.withTrimmedRight (10));
}
}
