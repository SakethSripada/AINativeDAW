#include "Bass808Face.h"

namespace daw::ui
{
Bass808Face::Bass808Face (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &hit, &level, &keys, &fewKeys }) addAndMakeVisible (c);
    level.setTitle ("Level", "Each note");
    addKnobs ({ { "decay", "Length" }, { "punch", "Punch" }, { "click", "Click" }, { "harmonics", "Harmonics" }, { "drive", "Drive" }, { "tone", "Tone" }, { "glideTime", "Slide" },
                { "punchTime", "Punch time" }, { "drop", "Drop" }, { "dropTime", "Drop time" }, { "attack", "Attack" }, { "hold", "Hold" }, { "release", "Release" },
                { "clickTone", "Click tone" }, { "clickTime", "Click time" }, { "shape", "Shape" }, { "phase", "Phase" }, { "glideCurve", "Bend" },
                { "transpose", "Transpose" }, { "tune", "Tune" }, { "velocity", "Velocity" }, { "keepLevel", "Even" } });
    addChoice ("mode", "Mode");
    addChoice ("retrigger", "Wave");
    addChoice ("driveCurve");
    addChoice ("glideMode");
    for (auto* id : { "mode", "retrigger" }) dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (44);
}

void Bass808Face::refresh()
{
    DeviceFace::refresh();
    setUsed ("punchTime", device.value ("punch") > 0.0f);
    setUsed ("dropTime", device.value ("drop") > 0.0f);
    setUsed ("driveCurve", device.value ("drive") > 0.0f);
    for (auto* id : { "clickTone", "clickTime" }) setUsed (id, device.value ("click") > 0.0f);
    for (auto* id : { "glideTime", "glideCurve" }) setUsed (id, device.choice ("glideMode") != 0);
}

void Bass808Face::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300, names = 264 + extra;
        putComponent (hit, { 8, 38, size.x - 16, 152 + extra });
        putKnob ("decay", 50, names, Knob::Size::large, 80);
        putKnobs ({ 92, names, size.x - 98, 0 }, Knob::Size::medium, { "punch", "click", "harmonics", "drive", "tone", "glideTime" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (hit, { 12, 48, 856, 264 });
        putKnob ("decay", 88, 422, Knob::Size::hero, 110);
        putKnobs ({ 180, 422, 684, 0 }, Knob::Size::large, { "punch", "click", "harmonics", "drive", "tone", "glideTime" });
        putComponent (keys, { 12, 464, 856, 58 });
        return;
    }

    putComponent (hit, { 12, 48, 610, 160 });
    putComponent (level, { 632, 48, 236, 160 });
    const auto group = [this] (juce::Rectangle<int> area, const char* title, int width, std::initializer_list<std::string_view> ids)
    {
        putGroup (area, title);
        putKnobs ({ area.getX() + 4, area.getY() + 72, width - 8, 0 }, Knob::Size::medium, ids);
    };
    group ({ 12, 218, 300, 96 }, "Pitch at the start", 300, { "punch", "punchTime", "drop", "dropTime" });
    group ({ 322, 218, 300, 96 }, "Level over time", 300, { "attack", "hold", "decay", "release" });
    group ({ 632, 218, 236, 96 }, "Click", 236, { "click", "clickTone", "clickTime" });
    group ({ 12, 324, 300, 96 }, "Body", 300, { "shape", "harmonics", "phase" });
    group ({ 322, 324, 300, 96 }, "Dirt", 180, { "drive", "tone" });
    put ("driveCurve", { 506, 362, 106, 24 });
    group ({ 632, 324, 236, 96 }, "Slide", 150, { "glideTime", "glideCurve" });
    put ("glideMode", { 780, 362, 80, 24 });
    group ({ 12, 430, 856, 94 }, "Notes", 340, { "transpose", "tune", "velocity", "keepLevel" });
    put ("mode", { 366, 446, 190, 24 });
    put ("retrigger", { 366, 482, 190, 24 });
    putComponent (fewKeys, { 580, 444, 278, 68 });
}
}
