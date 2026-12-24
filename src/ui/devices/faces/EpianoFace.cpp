#include "EpianoFace.h"

namespace daw::ui
{
EpianoFace::EpianoFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (display);
    addSegments ("model");
    addSegments ("tremolo");
    addKnobs ({ { "hardness", "Hammer" }, { "bell", "Bell" }, { "pickupPosition", "Position" }, { "pickupDistance", "Distance" }, { "decay", "Decay" }, { "damper", "Damper" },
                { "keyNoise", "Key" }, { "damperNoise", "Felt" }, { "wear", "Wear" },
                { "drive", "Drive" }, { "bass", "Bass" }, { "treble", "Treble" }, { "tremoloRate", "Rate" }, { "tremoloDepth", "Depth" },
                { "velocity", "Dynamics" }, { "touch", "Touch" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "stretch", "Stretch" }, { "width", "Width" }, { "level", "Level" } });
    addSlider ("voices", "Voices");
}

void EpianoFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putComponent (display, { 8, 38, 576, 158 + extra });
        putGroup ({ 592, 38, 180, 75 }, "Instrument");
        put ("model", { 602, 66, 160, ParameterSegments::height });
        putGroup ({ 592, 121, 180, 75 }, "Tremolo");
        put ("tremolo", { 602, 149, 160, ParameterSegments::height });
        putKnobs ({ 8, 264 + extra, size.x - 16, 0 }, Knob::Size::medium, { "hardness", "bell", "pickupDistance", "decay", "damper", "drive", "bass", "treble", "tremoloRate", "tremoloDepth", "level" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (display, { 12, 48, 796, 240 });
        putGroup ({ 12, 298, 376, 156 }, "Tone");
        put ("model", { 246, 302, 132, ParameterSegments::height });
        putKnobs ({ 16, 424, 368, 0 }, Knob::Size::large, { "hardness", "bell", "pickupDistance", "decay", "wear" });
        putGroup ({ 398, 298, 206, 156 }, "Amplifier");
        putKnobs ({ 402, 424, 198, 0 }, Knob::Size::large, { "drive", "bass", "treble" });
        putGroup ({ 614, 298, 194, 156 }, "Tremolo");
        put ("tremolo", { 624, 324, 174, ParameterSegments::height });
        putKnobs ({ 618, 424, 186, 0 }, Knob::Size::large, { "tremoloRate", "tremoloDepth" });
        return;
    }

    putComponent (display, { 12, 48, 796, 170 });
    putGroup ({ 12, 228, 390, 108 }, "Hammer, bar and pickup");
    put ("model", { 270, 232, 122, ParameterSegments::height });
    putKnobs ({ 16, 312, 382, 0 }, Knob::Size::medium, { "hardness", "bell", "pickupPosition", "pickupDistance", "decay", "damper" });
    putGroup ({ 412, 228, 193, 108 }, "Noises and wear");
    putKnobs ({ 416, 312, 185, 0 }, Knob::Size::medium, { "keyNoise", "damperNoise", "wear" });
    putGroup ({ 615, 228, 193, 108 }, "Amplifier");
    putKnobs ({ 619, 312, 185, 0 }, Knob::Size::medium, { "drive", "bass", "treble" });
    putGroup ({ 12, 346, 270, 108 }, "Tremolo");
    put ("tremolo", { 22, 382, 122, ParameterSegments::height });
    putKnobs ({ 150, 430, 128, 0 }, Knob::Size::medium, { "tremoloRate", "tremoloDepth" });
    putGroup ({ 292, 346, 516, 108 }, "Notes");
    putKnobs ({ 296, 430, 400, 0 }, Knob::Size::medium, { "velocity", "touch", "transpose", "tune", "stretch", "width" });
    put ("voices", { 700, 392, 98, ParameterSlider::height });
}

void EpianoFace::refresh()
{
    DeviceFace::refresh();
    for (auto* id : { "tremoloRate", "tremoloDepth" }) setUsed (id, device.choice ("tremolo") != 0);
}
}
