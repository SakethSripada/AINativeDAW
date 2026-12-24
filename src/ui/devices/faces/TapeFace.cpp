#include "TapeFace.h"

namespace daw::ui
{
TapeFace::TapeFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (machine);
    addAndMakeVisible (tone);
    addSegments ("medium");
    addChoice ("speed", "Speed");
    addSwitch ("noiseFades", "Stops with the sound");
    dynamic_cast<ParameterSwitch&> (control ("noiseFades")).setOnColor (device.color());
    addKnobs ({ { "drive", "Drive" }, { "bias", "Bias" }, { "bump", "Low bump" }, { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "wow", "Wow" }, { "flutter", "Flutter" }, { "dropouts", "Dropouts" },
                { "hiss", "Hiss" }, { "crackle", "Crackle" }, { "rumble", "Rumble" }, { "mix", "Mix" } });
}

void TapeFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        machine.setHasLabels (false);
        put ("medium", { 8, 36, 226, ParameterSegments::height });
        put ("speed", { size.x - 142, 37, 134, 22 });
        putComponent (machine, { 8, 66, size.x - 16, 144 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "drive", "wow", "flutter", "dropouts", "hiss", "highCut", "mix" });
        return;
    }

    put ("medium", { 12, 48, 280, ParameterSegments::height });
    put ("speed", { 648, 48, 140, 24 });

    if (page == Page::simple)
    {
        machine.setHasLabels (true);
        putComponent (machine, { 12, 80, 776, 244 });
        putKnob ("drive", 72, 434, Knob::Size::hero, 110);
        putKnobs ({ 134, 434, 654, 0 }, Knob::Size::large, { "wow", "flutter", "dropouts", "hiss", "crackle", "highCut" });
        return;
    }

    machine.setHasLabels (false);
    putComponent (machine, { 12, 80, 470, 154 });
    putComponent (tone, { 492, 80, 296, 154 });
    putGroup ({ 12, 244, 383, 102 }, "Recording");
    putKnobs ({ 16, 316, 375, 0 }, Knob::Size::normal, { "drive", "bias", "bump" });
    putGroup ({ 405, 244, 383, 102 }, "Motor and wear");
    putKnobs ({ 409, 316, 375, 0 }, Knob::Size::normal, { "wow", "flutter", "dropouts" });
    putGroup ({ 12, 356, 383, 102 }, "Noise");
    putKnobs ({ 16, 428, 230, 0 }, Knob::Size::normal, { "hiss", "crackle", "rumble" });
    put ("noiseFades", { 250, 400, 136, 22 });
    putGroup ({ 405, 356, 383, 102 }, "Cuts");
    putKnobs ({ 409, 428, 375, 0 }, Knob::Size::normal, { "lowCut", "highCut" });
}

void TapeFace::refresh()
{
    DeviceFace::refresh();
    setUsed ("speed", device.choice ("medium") != (int) dsp::tape::Medium::record);
    setUsed ("noiseFades", juce::jmax (device.value ("hiss"), device.value ("crackle"), device.value ("rumble")) > 0.0f);
}
}
