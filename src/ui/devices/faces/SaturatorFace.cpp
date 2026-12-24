#include "SaturatorFace.h"
#include "dsp/devices/saturator/SaturatorParameters.h"
#include "ui/devices/faces/ParameterTiles.h"
#include <iterator>

namespace daw::ui
{
namespace
{
using Parameters = dsp::SaturatorParameters;

/** Each curve as the device makes it, with enough drive to tell them apart. */
std::vector<juce::Path> picturesOfCurves()
{
    std::vector<juce::Path> pictures;
    SaturatorModel model;
    for (int c = 0; c < (int) std::size (dsp::saturatorCurveNames); ++c)
    {
        model.show (c, 12.0f);
        const auto out = model.curve();
        juce::Path p;
        for (int i = 0; i < SaturatorModel::points; ++i)
        {
            const juce::Point<float> at { SaturatorModel::inputAt (i) * 17.0f, -out[(std::size_t) i] * 13.5f };
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        pictures.push_back (std::move (p));
    }
    return pictures;
}
}

SaturatorFace::SaturatorFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &wave, &curve, &curves, &curveMenu }) addAndMakeVisible (c);
    add (std::make_unique<ParameterTiles> (device, "curve", 2, [pictures = picturesOfCurves()] (juce::Graphics& g, int choice, juce::Point<float> center)
    {
        g.strokePath (pictures[(std::size_t) choice], juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (center));
    }));
    addChoice ("quality", "Oversampling");
    addKnobs ({ { "drive", "Drive" }, { "ceiling", "Ceiling" }, { "softness", "Softness" }, { "bias", "Bias" }, { "tone", "Tone" }, { "lowLimit", "Only above" }, { "highLimit", "Only below" },
                { "mix", "Mix" }, { "output", "Output" } });
    addSwitch ("autoGain", "Auto gain");
    addSwitch ("strictCeiling", "Strict ceiling");
    addSwitch ("linearPhase", "Linear phase");
    for (auto* id : { "autoGain", "strictCeiling", "linearPhase" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
}

void SaturatorFace::layOut (Page page, juce::Point<int> size)
{
    wave.setHasLabels (page == Page::simple);

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        const auto second = putPair (wave, curve, { 8, 38, size.x - 16, 158 + more }, { 110, 190 });
        putComponent (curve, second.withTrimmedBottom (30));
        putComponent (curveMenu, second.withTop (second.getBottom() - 22));
        putKnob ("drive", 48, 270 + more, Knob::Size::large, 80);
        putKnobs ({ 90, 270 + more, size.x - 98, 0 }, Knob::Size::medium, { "ceiling", "bias", "tone", "output", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (wave, { 12, 48, 480, 246 });
        put ("curve", { 502, 48, 246, 246 });
        putGroup ({ 12, 304, 736, 130 }, "");
        putKnobs ({ 20, 412, 290, 0 }, Knob::Size::large, { "bias", "tone" });
        putKnob ("drive", 380, 412, Knob::Size::hero, 110);
        putKnobs ({ 450, 412, 290, 0 }, Knob::Size::large, { "lowLimit", "highLimit" });
        return;
    }

    putComponent (wave, { 12, 48, 470, 146 });
    putComponent (curve, { 492, 48, 256, 146 });
    putGroup ({ 12, 204, 736, 96 }, "Curve");
    putComponent (curves, { 20, 232, 720, ParameterSegments::height });
    put ("autoGain", { 20, 267, 98, 22 });
    put ("strictCeiling", { 124, 267, 98, 22 });
    put ("linearPhase", { 228, 267, 98, 22 });
    put ("quality", { 580, 267, 160, 22 });
    putGroup ({ 12, 310, 430, 120 }, "Amount");
    putKnobs ({ 16, 386, 422, 0 }, Knob::Size::medium, { "drive", "ceiling", "softness", "bias", "tone" });
    putGroup ({ 452, 310, 296, 120 }, "Distort only");
    putKnobs ({ 456, 386, 288, 0 }, Knob::Size::medium, { "lowLimit", "highLimit" });
}

/** Some are set in the picture. */
bool SaturatorFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    return id == "ceiling" || DeviceFace::isOnSimplePage (id, shown);
}

void SaturatorFace::refresh()
{
    DeviceFace::refresh();
    if (curves.isVisible()) curves.refresh();
    if (curveMenu.isVisible()) curveMenu.refresh();
    setUsed ("softness", device.choice ("curve") == Parameters::clip);
    knob ("lowLimit").setLabel (page() == Page::full ? "Above" : "Only above");
    knob ("highLimit").setLabel (page() == Page::full ? "Below" : "Only below");
}
}
