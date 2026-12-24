#include "RotaryFace.h"

namespace daw::ui
{
RotaryFace::RotaryFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (cabinet);
    addAndMakeVisible (lever);
    addSwitch ("wheel", "Wheel switches speed");
    addKnobs ({ { "hornSlow", "Slow" }, { "hornFast", "Fast" }, { "hornRise", "Rise" }, { "drumSlow", "Slow" }, { "drumFast", "Fast" }, { "drumRise", "Rise" },
                { "drive", "Drive" }, { "balance", "Drum / Horn" }, { "highCut", "High cut" }, { "distance", "Distance" }, { "width", "Width" }, { "room", "Room" }, { "mix", "Mix" } });
    dynamic_cast<ParameterSwitch&> (control ("wheel")).setOnColor (device.color());
}

void RotaryFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putComponent (cabinet, { 8, 38, 340, size.y - 46 });
        putComponent (lever, { 356, 40, 128, 160 + extra });
        putKnob ("drive", 562, 114, Knob::Size::large, 90);
        putKnob ("distance", 528, 187, Knob::Size::medium, 62);
        putKnob ("width", 596, 187, Knob::Size::medium, 62);
        putKnobs ({ 356, 266 + extra, size.x - 364, 0 }, Knob::Size::medium, { "balance", "highCut", "room", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (cabinet, { 12, 48, 520, 402 });
        putGroup ({ 542, 48, 226, 196 }, "Speed");
        putComponent (lever, { 552, 62, 206, 146 });
        put ("wheel", { 575, 214, 160, 22 });
        putGroup ({ 542, 254, 226, 196 }, "Cabinet");
        putKnobs ({ 546, 350, 218, 0 }, Knob::Size::large, { "drive", "room" });
        putKnobs ({ 546, 426, 218, 0 }, Knob::Size::medium, { "balance", "highCut", "distance" });
        return;
    }

    putComponent (cabinet, { 12, 48, 520, 246 });
    putGroup ({ 542, 48, 226, 246 }, "Speed");
    putComponent (lever, { 552, 70, 206, 170 });
    put ("wheel", { 575, 258, 160, 22 });

    struct Part { const char* title; std::initializer_list<std::string_view> ids; };
    int x = 12;
    for (auto& [title, ids] : { Part { "Horn", { "hornSlow", "hornFast", "hornRise" } }, Part { "Drum", { "drumSlow", "drumFast", "drumRise" } },
                                Part { "Cabinet", { "drive", "balance", "highCut" } }, Part { "Microphones", { "distance", "room" } } })
    {
        const juce::Rectangle<int> area (x, 304, 182, 146);
        putGroup (area, title);
        putKnobs ({ area.getX() + 4, 404, area.getWidth() - 8, 0 }, Knob::Size::medium, ids);
        x = area.getRight() + 9;
    }
}

void RotaryFace::refresh()
{
    DeviceFace::refresh();
    lever.refresh();
}
}
