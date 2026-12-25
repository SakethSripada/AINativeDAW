#include "CompressorFace.h"
#include "dsp/devices/compressor/CompressorParameters.h"

namespace daw::ui
{
void CompressorCurve::refresh()
{
    const float input = device.workspace.transport.isPlaying() ? juce::jlimit (quietest, 0.0f, device.meter (1)) : quietest;
    if (std::abs (input - shownInput) > 0.1f)
    {
        const auto around = [this] { return juce::Rectangle<float> (14.0f, 14.0f).withCentre (dot()).getSmallestIntegerContainer(); };
        repaint (around());
        shownInput = input;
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

    std::vector<Handle> result { { "Threshold", { xOf (threshold), yOf (compressedLevel (device, threshold)) }, { "threshold", levelAt }, {} } };
    if (threshold < -1.0f) result.push_back ({ "Ratio", { (float) getWidth() - 7.0f, juce::jmax (7.0f, yOf (compressedLevel (device, 0.0f))) }, {}, { "ratio", ratioAt } });
    return result;
}

void CompressorCurve::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    for (float db = -45.0f; db < 0.0f; db += 15.0f)
    {
        g.fillRect (grid.down (xOf (db), 0.0f, (float) getHeight()));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }

    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawLine (0.0f, (float) getHeight(), (float) getWidth(), 0.0f, 1.0f);
}

void CompressorCurve::drawShape (juce::Graphics& g)
{
    juce::Path line;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        const float y = yOf (compressedLevel (device, (1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y); else line.lineTo ((float) x, y);
    }

    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}

void CompressorCurve::draw (juce::Graphics& g)
{
    if (shownInput > quietest) drawHandle (g, dot(), color::on, 9.0f);
}

//==============================================================================
CompressorFace::CompressorFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &history, &curve, &dial, &styleMenu, &sidechain }) addAndMakeVisible (c);
    addKnobs ({ { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "attack", "Attack" }, { "release", "Release" }, { "makeup", "Makeup" }, { "mix", "Mix" },
                { "knee", "Knee" }, { "range", "Range" }, { "stereoLink", "Link" }, { "hold", "Hold" },
                { "sidechainLowCut", "Low cut" }, { "sidechainHighCut", "High cut" }, { "sidechainBellFreq", "Bell" }, { "sidechainBellGain", "Gain" }, { "sidechainBellQ", "Width" } });
    addSlider ("detector", "Average");
    addSlider ("rmsTime", "Over");
    addSegments ("style");
    addChoice ("lookahead", "Looks ahead");
    addSwitch ("autoMakeup", "Auto makeup");
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("sidechainListen", "Listen");
    for (auto* id : { "autoMakeup", "autoRelease" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
}

void CompressorFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        // A higher panel is for the displays.
        const int h = 128 + size.y - 300, names = 272 + size.y - 300;
        history.setHasLabels (false);
        const auto second = putPair (history, dial, { 8, 66, size.x - 16, h }, { 122, 128 });
        dial.setScale ({ second.getWidth() / 2, 74 }, 37, false);
        sidechain.setWords ("Sidechain", "Nothing");
        putComponent (sidechain, { 10, 36, 250, 22 });
        putComponent (styleMenu, { size.x - 130, 36, 122, 22 });
        putKnob ("threshold", 46, names, Knob::Size::large, 80);
        putKnobs ({ 86, names, size.x - 94, 0 }, Knob::Size::medium, { "ratio", "attack", "release", "makeup", "mix" });
        return;
    }

    history.setHasLabels (page == Page::simple);

    if (page == Page::simple)
    {
        putComponent (history, { 12, 48, 500, 250 });
        putComponent (dial, { 522, 48, 226, 250 });
        dial.setScale ({ 113, 138 }, 72, true);
        put ("style", { 530, 264, 210, ParameterSegments::height });
        putKnob ("threshold", 66, 406, Knob::Size::hero, 108);
        putKnobs ({ 128, 406, 502, 0 }, Knob::Size::large, { "ratio", "attack", "release", "makeup" });

        putGroup ({ 640, 314, 108, 116 }, "Sidechain");
        sidechain.setWords ({}, "Nothing");
        putComponent (sidechain, { 650, 340, 88, 22 });
        put ("autoMakeup", { 650, 370, 88, 22 });
        put ("autoRelease", { 650, 397, 88, 22 });
        return;
    }

    putComponent (history, { 12, 48, 446, 146 });
    putComponent (curve, { 468, 48, 146, 146 });
    putComponent (dial, { 624, 48, 124, 146 });
    dial.setScale ({ 62, 86 }, 40, false);

    putGroup ({ 12, 204, 466, 96 }, "Level");
    putKnobs ({ 16, 272, 458, 0 }, Knob::Size::normal, { "threshold", "ratio", "knee", "range", "makeup", "stereoLink" });
    putGroup ({ 488, 204, 260, 96 }, "Time");
    putKnobs ({ 492, 272, 252, 0 }, Knob::Size::normal, { "attack", "hold", "release" });

    putGroup ({ 12, 310, 466, 120 }, "What it listens to");
    sidechain.setWords ("Sound", "This track");
    putComponent (sidechain, { 20, 336, 186, 22 });
    put ("sidechainListen", { 20, 368, 76, 22 });
    put ("detector", { 20, 400, 91, ParameterSlider::height });
    put ("rmsTime", { 115, 400, 91, ParameterSlider::height });
    putKnobs ({ 214, 378, 260, 0 }, Knob::Size::normal, { "sidechainLowCut", "sidechainHighCut", "sidechainBellFreq", "sidechainBellGain", "sidechainBellQ" });

    putGroup ({ 488, 310, 260, 120 }, "Character");
    put ("style", { 496, 336, 244, ParameterSegments::height });
    put ("lookahead", { 496, 368, 244, 22 });
    put ("autoMakeup", { 496, 398, 119, 22 });
    put ("autoRelease", { 621, 398, 119, 22 });
}

void CompressorFace::refresh()
{
    DeviceFace::refresh();
    styleMenu.refresh();
    sidechain.refresh();

    using Parameters = dsp::CompressorParameters;
    const int style = device.choice ("style");
    const bool hasDetector = style == Parameters::clean || style == Parameters::opto;
    setUsed ("detector", hasDetector);
    setUsed ("rmsTime", (hasDetector && device.value ("detector") > 0.0f) || style == Parameters::glue);
    for (auto* id : { "sidechainBellFreq", "sidechainBellQ" }) setUsed (id, device.value ("sidechainBellGain") != 0.0f);
}
}
