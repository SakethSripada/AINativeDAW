#include "DelayFace.h"
#include "dsp/control/TempoSync.h"

namespace daw::ui
{
DelayFace::DelayFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &hops, &leftNote, &rightNote, &leftTime, &rightTime, &modes }) addAndMakeVisible (c);
    addSwitch ("sync", "In time");
    addSwitch ("freeze", "Freeze");
    for (auto* id : { "sync", "freeze" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addChoice ("mode");
    addChoice ("leftNote", "Left");
    addChoice ("rightNote", "Right");
    addSlider ("leftTime", "Left");
    addSlider ("rightTime", "Right");
    addChoice ("changeMode", "Change");
    addSlider ("glide", "Glide");
    addSlider ("offset", "Offset");
    for (auto* id : { "leftNote", "rightNote" }) dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (36);
    addKnobs ({ { "feedback", "Feedback" }, { "diffusion", "Blur" }, { "drive", "Drive" }, { "lowCut", "Low cut" }, { "highCut", "Brightness" }, { "resonance", "Resonance" },
                { "modulationRate", "Rate" }, { "modulationDepth", "Wobble" }, { "duck", "Duck" }, { "duckRelease", "Release" }, { "mix", "Mix" } });
}

void DelayFace::layOut (Page page, juce::Point<int> size)
{
    const bool isFull = page == Page::full;
    wasSynced = device.isOn ("sync");
    hops.setHasLabels (page != Page::docked);
    knob ("highCut").setLabel (isFull ? "High cut" : "Brightness");
    knob ("diffusion").setLabel (isFull ? "Diffusion" : "Blur");
    knob ("modulationDepth").setLabel (isFull ? "Depth" : "Wobble");
    auto& left = wasSynced ? leftNote : leftTime;
    auto& right = wasSynced ? rightNote : rightTime;

    if (page == Page::docked)
    {
        const int more = size.y - 300, names = 270 + more;
        putComponent (hops, { 8, 38, size.x - 16, 158 + more });
        putComponent (left, { 8, 206 + more, 98, 46 });
        putComponent (right, { 110, 206 + more, 98, 46 });
        put ("sync", { 8, 262 + more, 52, 22 });
        put ("freeze", { 64, 262 + more, 52, 22 });
        put ("mode", { 120, 262 + more, 88, 22 });
        putKnob ("feedback", 250, names, Knob::Size::large, 76);
        putKnobs ({ 290, names, size.x - 296, 0 }, Knob::Size::medium, { "highCut", "diffusion", "duck", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (hops, { 12, 48, 736, 250 });
        putComponent (modes, { 12, 310, 226, ParameterSegments::height });
        putComponent (left, { 12, 342, 110, 66 });
        putComponent (right, { 128, 342, 110, 66 });
        put ("sync", { 12, 414, 110, 22 });
        put ("freeze", { 128, 414, 110, 22 });
        putKnob ("feedback", 304, 412, Knob::Size::hero, 110);
        putKnobs ({ 362, 412, 386, 0 }, Knob::Size::large, { "highCut", "diffusion", "modulationDepth", "duck" });
        return;
    }

    putComponent (hops, { 12, 48, 736, 146 });
    putGroup ({ 12, 204, 360, 120 }, "Time");
    put ("sync", { 20, 230, 60, 22 });
    put ("leftNote", { 88, 230, 134, 22 });
    put ("rightNote", { 230, 230, 134, 22 });
    put ("mode", { 20, 262, 100, 22 });
    put ("leftTime", { 128, 263, 114, ParameterSlider::height });
    put ("rightTime", { 250, 263, 114, ParameterSlider::height });
    put ("changeMode", { 20, 292, 144, 22 });
    put ("glide", { 172, 293, 92, ParameterSlider::height });
    put ("offset", { 272, 293, 92, ParameterSlider::height });
    putGroup ({ 382, 204, 366, 120 }, "Echoes");
    putKnobs ({ 386, 280, 280, 0 }, Knob::Size::normal, { "feedback", "diffusion", "drive" });
    put ("freeze", { 674, 246, 64, 22 });

    putGroup ({ 12, 334, 360, 100 }, "Tone of the echoes");
    putKnobs ({ 16, 403, 352, 0 }, Knob::Size::normal, { "lowCut", "highCut", "resonance" });
    putGroup ({ 382, 334, 366, 100 }, "Movement and space");
    putKnobs ({ 386, 403, 358, 0 }, Knob::Size::normal, { "modulationRate", "modulationDepth", "duck", "duckRelease" });
}

void DelayFace::refresh()
{
    const bool isSynced = device.isOn ("sync");
    if (isSynced != wasSynced && getWidth() > 0) resized();
    DeviceFace::refresh();
    if (modes.isVisible()) modes.refresh();

    for (auto* id : { "leftNote", "rightNote" }) setUsed (id, isSynced);
    for (auto* id : { "leftTime", "rightTime" }) setUsed (id, ! isSynced);
    setUsed ("glide", device.choice ("changeMode") == 0);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);

    const bool isMidSide = device.choice ("mode") == (int) dsp::delay::Mode::midSide;
    const double tempo = device.workspace.scene.tempoAt (device.workspace.transport.position());
    for (auto* box : { &leftNote, &rightNote, &leftTime, &rightTime })
    {
        if (! box->isVisible()) continue;
        box->refresh();
        box->setLabel (box == &leftNote || box == &leftTime ? (isMidSide ? "Middle" : "Left") : (isMidSide ? "Sides" : "Right"));

        // The other way to say it: the time of a note, or the note that a time is close to.
        const float value = device.value (box->id);
        const bool isNote = box == &leftNote || box == &rightNote;
        box->setBelow (isNote ? timeText (dsp::noteLengthBeats (juce::roundToInt (value)) * 60000.0 / tempo)
                              : "about " + toJuce (dsp::noteLengthNames[(std::size_t) EchoHops::nearestNote (value * 0.001, tempo)]));
    }
}
}
