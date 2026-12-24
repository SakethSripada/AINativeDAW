#include "OrganFace.h"

namespace daw::ui
{
OrganFace::OrganFace (std::unique_ptr<ShownDevice> d)
    : DeviceFace (std::move (d)),
      percussion (device, "percussion", { { {}, { { 0, "Off" }, { 1, "Octave" }, { 2, "Fifth" } } } }),
      vibrato (device, "vibrato", { { "Vibrato", { { 1, "1" }, { 2, "2" }, { 3, "3" } } }, { "Chorus", { { 4, "1" }, { 5, "2" }, { 6, "3" } } }, { "Still", { { 0, "Off" } } } })
{
    for (auto* c : std::initializer_list<juce::Component*> { &bars, &keys, &percussion, &vibrato }) addAndMakeVisible (c);
    for (int i = 0; i < DrawbarDisplay::numBars; ++i)
    {
        const auto& info = device.info (device.indexOf (DrawbarDisplay::idOf (i)));
        addSlider (info.id, std::string (info.name).c_str());
    }
    addKnobs ({ { "percussionLevel", "Level" }, { "percussionDecay", "Decay" }, { "vibratoRate", "Rate" }, { "click", "Key click" }, { "leakage", "Leakage" },
                { "drive", "Drive" }, { "bass", "Bass" }, { "treble", "Treble" }, { "velocity", "Dynamics" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "level", "Level" } });
    addSwitch ("foldback", "Foldback");
    dynamic_cast<ParameterSwitch&> (control ("foldback")).setOnColor (device.color());
    addSlider ("voices", "Voices");
}

void OrganFace::putPercussion (juce::Rectangle<int> area)
{
    putGroup (area, "Percussion");
    if (area.getWidth() < 260)
    {
        putComponent (percussion, { area.getX() + 10, area.getY() + 26, area.getWidth() - 20, ChoiceGrid::rowHeight });
        putKnobs ({ area.getX() + 30, area.getY() + 95, area.getWidth() - 60, 0 }, Knob::Size::normal, { "percussionLevel", "percussionDecay" });
        return;
    }
    putComponent (percussion, { area.getX() + 10, area.getCentreY() - 10, area.getWidth() - 144, ChoiceGrid::rowHeight });
    putKnobs ({ area.getRight() - 128, area.getCentreY() + 16, 124, 0 }, Knob::Size::medium, { "percussionLevel", "percussionDecay" });
}

void OrganFace::putVibrato (juce::Rectangle<int> area)
{
    putGroup (area, "Vibrato and chorus");
    putComponent (vibrato, { area.getX() + 10, area.getY() + (area.getHeight() - ChoiceGrid::heightFor (3) + 18) / 2, area.getWidth() - 100, ChoiceGrid::heightFor (3) });
    putKnob ("vibratoRate", area.getRight() - 42, area.getCentreY() + 28, Knob::Size::medium, 70);
}

void OrganFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putComponent (bars, { 8, 38, 336, size.y - 46 });
        putPercussion ({ 354, 38, 208, 120 });
        putVibrato ({ 570, 38, 202, 120 });
        putKnob ("drive", 396, 262 + extra, Knob::Size::large, 90);
        putKnobs ({ 446, 262 + extra, size.x - 452, 0 }, Knob::Size::medium, { "click", "leakage", "bass", "treble", "level" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (bars, { 12, 48, 520, 256 });
        putPercussion ({ 542, 48, 306, 110 });
        putVibrato ({ 542, 168, 306, 136 });
        putComponent (keys, { 12, 314, 614, 186 });
        putKnob ("drive", 690, 396, Knob::Size::large, 90);
        putKnob ("click", 790, 396, Knob::Size::large, 90);
        putKnobs ({ 636, 478, 212, 0 }, Knob::Size::medium, { "leakage", "bass", "treble" });
        return;
    }

    putComponent (bars, { 12, 48, 366, 210 });
    for (int i = 0; i < DrawbarDisplay::numBars; ++i) put (DrawbarDisplay::idOf (i), { 388, 48 + i * 210 / 9, 130, ParameterSlider::height });
    putPercussion ({ 528, 48, 320, 100 });
    putVibrato ({ 528, 158, 320, 100 });

    putGroup ({ 12, 268, 270, 104 }, "Wheels and contacts");
    putKnobs ({ 16, 350, 160, 0 }, Knob::Size::medium, { "click", "leakage" });
    put ("foldback", { 186, 314, 86, 22 });
    putGroup ({ 292, 268, 226, 104 }, "Amplifier");
    putKnobs ({ 296, 350, 218, 0 }, Knob::Size::medium, { "drive", "bass", "treble" });
    putGroup ({ 528, 268, 320, 104 }, "Notes");
    putKnobs ({ 532, 350, 210, 0 }, Knob::Size::medium, { "velocity", "transpose", "tune" });
    put ("voices", { 746, 314, 92, ParameterSlider::height });
    putComponent (keys, { 12, 382, 836, 120 });
}

void OrganFace::refresh()
{
    DeviceFace::refresh();
    percussion.refresh();
    vibrato.refresh();
    for (auto* id : { "percussionLevel", "percussionDecay" }) setUsed (id, device.choice ("percussion") != 0);
    setUsed ("vibratoRate", device.choice ("vibrato") != 0);
}
}
