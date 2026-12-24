#include "ClipperFace.h"

namespace daw::ui
{
ClipperFace::ClipperFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (waves);
    addAndMakeVisible (curve);
    addKnobs ({ { "input", "Input" }, { "ceiling", "Ceiling" }, { "knee", "Round corner" }, { "link", "Link" }, { "lowSplit", "Low split" }, { "highSplit", "High split" }, { "mix", "Mix" } });
    addSegments ("bands");
    addChoice ("quality", "Oversampling");
    addSwitch ("levelMatch", "Match level");
    addSwitch ("strict", "Never over");
    for (auto* id : { "levelMatch", "strict" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
}

void ClipperFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        putComponent (waves, { 8, 38, size.x - 170, 172 + more });
        putComponent (curve, { size.x - 154, 38, 146, 172 + more });
        putKnobs ({ 8, 270 + more, 366, 0 }, Knob::Size::medium, { "input", "ceiling", "knee", "link", "mix" });
        put ("levelMatch", { size.x - 98, 226 + more, 90, 22 });
        put ("strict", { size.x - 98, 254 + more, 90, 22 });
        return;
    }

    putComponent (waves, { 12, 48, 516, 240 });
    putComponent (curve, { 538, 48, 230, 240 });

    if (page == Page::simple)
    {
        putKnob ("input", 72, 406, Knob::Size::hero, 110);
        putKnobs ({ 140, 406, 388, 0 }, Knob::Size::large, { "ceiling", "knee", "link" });
        putGroup ({ 538, 300, 230, 134 }, "");
        put ("levelMatch", { 550, 314, 206, 24 });
        put ("strict", { 550, 346, 206, 24 });
        put ("quality", { 550, 392, 206, 24 });
        return;
    }

    putGroup ({ 12, 300, 280, 134 }, "Level");
    putKnobs ({ 16, 384, 272, 0 }, Knob::Size::medium, { "input", "ceiling", "knee", "link" });
    putGroup ({ 302, 300, 226, 134 }, "Bands that are cut apart");
    put ("bands", { 314, 328, 202, ParameterSegments::height });
    putKnobs ({ 306, 408, 218, 0 }, Knob::Size::normal, { "lowSplit", "highSplit" });
    putGroup ({ 538, 300, 230, 134 }, "");
    put ("levelMatch", { 550, 314, 206, 24 });
    put ("strict", { 550, 346, 206, 24 });
    put ("quality", { 550, 392, 206, 24 });
}

void ClipperFace::refresh()
{
    DeviceFace::refresh();
    setUsed ("lowSplit", device.choice ("bands") > 0);
    setUsed ("highSplit", device.choice ("bands") > 1);
}
}
