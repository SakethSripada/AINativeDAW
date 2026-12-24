#include "GateFace.h"

namespace daw::ui
{
using Parameters = dsp::GateParameters;

GateFace::GateFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &history, &curve, &sidechain }) addAndMakeVisible (c);
    addKnobs ({ { "threshold", "Opens at" }, { "hysteresis", "Shuts lower" }, { "ratio", "Ratio" }, { "range", "Shuts out" }, { "boost", "Boost" }, { "attack", "Attack" }, { "hold", "Hold" }, { "release", "Release" },
                { "mix", "Mix" }, { "sidechainLowCut", "Low cut" }, { "sidechainHighCut", "High cut" } });
    addSegments ("mode");
    addChoice ("trigger", "Opens to");
    addChoice ("lookahead", "Looks ahead");
    addSwitch ("flip", "The other way round");
    addSwitch ("sidechainListen", "Listen");
    for (auto* id : { "flip", "sidechainListen" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
}

void GateFace::layOut (Page page, juce::Point<int> size)
{
    arranged = device.choice ("mode");
    const bool isGate = arranged == Parameters::gate;
    const std::string_view amount = arranged == Parameters::upward ? "boost" : "range", second = isGate ? "hysteresis" : "ratio";
    history.setHasLabels (page != Page::docked);

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("mode", { 8, 36, 210, ParameterSegments::height });
        sidechain.setWords ("Listens to", "This track");
        putComponent (sidechain, { 230, 37, size.x - 238, 22 });
        putPair (history, curve, { 8, 66, size.x - 16, 132 + more }, { 162, 160 });
        putKnob ("threshold", 46, 270 + more, Knob::Size::large, 76);
        putKnobs ({ 86, 270 + more, size.x - 94, 0 }, Knob::Size::medium, { second, amount, "attack", "hold", "release", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (history, { 12, 48, 530, 252 });
        putComponent (curve, { 552, 48, 216, 220 });
        put ("mode", { 552, 276, 216, ParameterSegments::height });
        putKnob ("threshold", 72, 414, Knob::Size::hero, 110);
        putKnobs ({ 134, 414, 408, 0 }, Knob::Size::large, { second, amount, "attack", "hold", "release" });
        putGroup ({ 552, 310, 216, 122 }, "What it listens to");
        sidechain.setWords ("Sound", "This track");
        putComponent (sidechain, { 562, 338, 196, 22 });
        put ("trigger", { 562, 368, 196, 22 });
        put ("flip", { 562, 400, 196, 22 });
        return;
    }

    putComponent (history, { 12, 48, 594, 146 });
    putComponent (curve, { 616, 48, 152, 146 });
    putGroup ({ 12, 204, 430, 104 }, "Level");
    putKnobs ({ 16, 277, 422, 0 }, Knob::Size::normal, { "threshold", "hysteresis", "ratio", "range", "boost" });
    putGroup ({ 452, 204, 316, 104 }, "Time");
    putKnobs ({ 456, 277, 308, 0 }, Knob::Size::normal, { "attack", "hold", "release" });
    putGroup ({ 12, 318, 430, 116 }, "What it listens to");
    sidechain.setWords ("Sound", "This track");
    putComponent (sidechain, { 22, 344, 206, 22 });
    put ("trigger", { 22, 372, 206, 22 });
    put ("sidechainListen", { 22, 402, 206, 22 });
    putKnobs ({ 236, 392, 202, 0 }, Knob::Size::medium, { "sidechainLowCut", "sidechainHighCut" });
    putGroup ({ 452, 318, 316, 116 }, "Way of working");
    put ("mode", { 462, 344, 296, ParameterSegments::height });
    put ("lookahead", { 462, 374, 296, 22 });
    put ("flip", { 462, 402, 296, 22 });
}

void GateFace::refresh()
{
    if (device.choice ("mode") != arranged && getWidth() > 0) resized();
    DeviceFace::refresh();
    sidechain.refresh();

    const int mode = device.choice ("mode");
    const bool isGate = mode == Parameters::gate, usesLevel = ! isGate || device.choice ("trigger") != Parameters::notes;
    for (auto* id : { "trigger", "flip" }) setUsed (id, isGate);
    setUsed ("ratio", ! isGate);
    setUsed ("range", mode != Parameters::upward);
    setUsed ("boost", mode == Parameters::upward);
    setUsed ("threshold", usesLevel);
    setUsed ("hysteresis", isGate && usesLevel);
}
}
