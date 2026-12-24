#include "GrainDelayFace.h"

namespace daw::ui
{
GrainDelayFace::GrainDelayFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (stream);
    addSwitch ("sync", "In time");
    addChoice ("delayNote", "Delay");
    addSlider ("time", "Delay");
    addSwitch ("freeze", "Freeze");
    for (auto* id : { "sync", "freeze" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addKnobs ({ { "grainSize", "Grain size" }, { "grainRate", "Density" }, { "scatter", "Scatter" }, { "pitch", "Pitch" }, { "pitchSpread", "Pitch spread" }, { "backward", "Backward" }, { "spread", "Sides" },
                { "shape", "Edges" }, { "feedback", "Feedback" }, { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "mix", "Mix" } });
}

void GrainDelayFace::layOut (Page page, juce::Point<int> size)
{
    const bool isDocked = page == Page::docked;
    const int edgeOf = isDocked ? 8 : 12, y = isDocked ? 36 : 48, h = isDocked ? 22 : 24;
    put ("sync", { edgeOf, y, 64, h });
    wasSynced = device.isOn ("sync");
    if (wasSynced || page == Page::full) put ("delayNote", { edgeOf + 74, y, 170, h });
    if (! wasSynced || page == Page::full) put ("time", { edgeOf + (page == Page::full ? 254 : 74), y + (h - ParameterSlider::height) / 2, 170, ParameterSlider::height });
    put ("freeze", { size.x - edgeOf - 88, y, 88, h });
    stream.setHasLabels (! isDocked);

    if (isDocked)
    {
        const int more = size.y - 300;
        putComponent (stream, { 8, 64, size.x - 16, 146 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "feedback", "grainSize", "grainRate", "scatter", "pitch", "pitchSpread", "backward", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (stream, { 12, 80, 776, 238 });
        putKnob ("feedback", 72, 426, Knob::Size::hero, 110);
        putKnobs ({ 134, 426, 654, 0 }, Knob::Size::large, { "grainSize", "grainRate", "scatter", "pitch", "backward", "spread" });
        return;
    }

    putComponent (stream, { 12, 80, 776, 158 });
    putGroup ({ 12, 248, 383, 98 }, "Grains");
    putKnobs ({ 16, 317, 375, 0 }, Knob::Size::normal, { "grainSize", "grainRate", "scatter", "shape" });
    putGroup ({ 405, 248, 383, 98 }, "Pitch and direction");
    putKnobs ({ 409, 317, 375, 0 }, Knob::Size::normal, { "pitch", "pitchSpread", "backward", "spread" });
    putGroup ({ 12, 356, 776, 98 }, "What goes round again");
    putKnobs ({ 16, 425, 375, 0 }, Knob::Size::normal, { "feedback", "lowCut", "highCut" });
}

void GrainDelayFace::refresh()
{
    if (device.isOn ("sync") != wasSynced && getWidth() > 0) resized();
    DeviceFace::refresh();
    setUsed ("delayNote", device.isOn ("sync"));
    setUsed ("time", ! device.isOn ("sync"));
}
}
