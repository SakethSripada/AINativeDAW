#include "MalletFace.h"

namespace daw::ui
{
namespace
{
/** By what is struck: bars, tines, bells, and strings. */
std::vector<ChoiceGrid::Row> modelRows()
{
    return { { "Bars", { { 0, "Marimba" }, { 1, "Vibraphone" }, { 2, "Xylophone" }, { 3, "Glockenspiel" } } },
             { "Tines", { { 4, "Kalimba" }, { 5, "Music Box" } } },
             { "Bells", { { 6, "Tubular" }, { 7, "Church" }, { 8, "Glass" }, { 9, "Steel Drum" } } },
             { "Strings", { { 10, "Harp" }, { 11, "Nylon" }, { 12, "Steel" }, { 13, "Zither" }, { 14, "Violin" } } } };
}
}

MalletFace::MalletFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d)), models (device, "model", modelRows())
{
    for (auto* c : std::initializer_list<juce::Component*> { &display, &models, &modelMenu }) addAndMakeVisible (c);
    addSwitch ("ring", "Let ring");
    addKnobs ({ { "hardness", "Hardness" }, { "position", "Position" }, { "noise", "Noise" },
                { "decay", "Decay" }, { "tone", "Tone" }, { "stiffness", "Stiffness" }, { "body", "Body" }, { "release", "Release" },
                { "motorRate", "Motor rate" }, { "motorDepth", "Motor" },
                { "velocity", "Dynamics" }, { "touch", "Touch" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "width", "Width" }, { "level", "Level" } });
    dynamic_cast<ParameterSwitch&> (control ("ring")).setOnColor (device.color());
    addSlider ("voices", "Voices");
}

void MalletFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putComponent (display, { 8, 38, 556, 158 + extra });
        putGroup ({ 572, 38, 160, 158 + extra }, "Instrument");
        putComponent (modelMenu, { 582, 66, 140, 24 });
        put ("ring", { 582, 98, 140, 22 });
        putKnobs ({ 576, 172, 152, 0 }, Knob::Size::normal, { "velocity", "width" });
        putKnobs ({ 8, 264 + extra, size.x - 16, 0 }, Knob::Size::medium, { "hardness", "position", "noise", "decay", "tone", "stiffness", "body", "release", "motorRate", "motorDepth", "level" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (display, { 12, 48, 796, 256 });
        putGroup ({ 12, 314, 390, 160 }, "Instrument");
        putComponent (models, { 22, 350, 370, ChoiceGrid::heightFor (4) });
        putGroup ({ 412, 314, 396, 160 }, "Sound");
        put ("ring", { 722, 320, 76, 22 });
        putKnobs ({ 416, 440, 388, 0 }, Knob::Size::large, { "hardness", "decay", "tone", "body", "motorDepth", "motorRate" });
        return;
    }

    putComponent (display, { 12, 48, 796, 180 });
    putGroup ({ 12, 238, 390, 130 }, "Instrument");
    putComponent (models, { 22, 264, 370, ChoiceGrid::heightFor (4) });
    putGroup ({ 412, 238, 193, 130 }, "Stroke");
    putKnobs ({ 416, 336, 185, 0 }, Knob::Size::medium, { "hardness", "position", "noise" });
    putGroup ({ 615, 238, 193, 130 }, "Motor under the tubes");
    putKnobs ({ 619, 336, 185, 0 }, Knob::Size::medium, { "motorRate", "motorDepth" });
    putGroup ({ 12, 378, 390, 96 }, "Material");
    putKnobs ({ 16, 450, 300, 0 }, Knob::Size::medium, { "decay", "tone", "stiffness", "body", "release" });
    put ("ring", { 322, 416, 70, 22 });
    putGroup ({ 412, 378, 396, 96 }, "Notes");
    putKnobs ({ 416, 450, 300, 0 }, Knob::Size::medium, { "velocity", "touch", "transpose", "tune", "width" });
    put ("voices", { 720, 417, 80, ParameterSlider::height });
}

void MalletFace::refresh()
{
    DeviceFace::refresh();
    models.refresh();
    modelMenu.refresh();
    setUsed ("release", ! device.isOn ("ring"));
    setUsed ("body", dsp::mallet::buildOf (device.choice ("model")).body[0].level > 0.0f);
    setUsed ("motorRate", device.value ("motorDepth") > 0.0f);
}
}
