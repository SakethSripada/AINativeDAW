#include "LimiterFace.h"

namespace daw::ui
{
LimiterFace::LimiterFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (picture);
    addAndMakeVisible (loudness);
    addKnobs ({ { "gain", "Gain" }, { "ceiling", "Ceiling" }, { "release", "Release" }, { "lookahead", "Looks ahead" }, { "stereoLink", "Link" }, { "clipAmount", "Soft clip" } });
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("truePeak", "True peaks");
    addSwitch ("matchLoudness", "Match loudness");
    for (auto* id : { "autoRelease", "truePeak", "matchLoudness" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
}

void LimiterFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        picture.setHasLabels (false);
        putComponent (picture, { 8, 38, size.x - 196, 172 + more });
        putComponent (loudness, { size.x - 180, 38, 172, 172 + more });
        putKnobs ({ 8, 270 + more, 330, 0 }, Knob::Size::medium, { "gain", "ceiling", "release", "clipAmount" });
        int y = 217 + more;
        for (auto* id : { "autoRelease", "truePeak", "matchLoudness" }) { put (id, { size.x - 122, y, 114, 22 }); y += 25; }
        return;
    }

    picture.setHasLabels (true);

    if (page == Page::simple)
    {
        putComponent (picture, { 12, 48, 540, 262 });
        putComponent (loudness, { 562, 48, 206, 262 });
        putKnob ("gain", 72, 418, Knob::Size::hero, 110);
        putKnobs ({ 140, 418, 412, 0 }, Knob::Size::large, { "ceiling", "release", "clipAmount" });
        putGroup ({ 562, 322, 206, 112 }, "");
        int y = 334;
        for (auto* id : { "autoRelease", "truePeak", "matchLoudness" }) { put (id, { 574, y, 182, 24 }); y += 32; }
        return;
    }

    putComponent (picture, { 12, 48, 540, 272 });
    putComponent (loudness, { 562, 48, 206, 272 });
    putGroup ({ 12, 332, 370, 102 }, "Level");
    putKnobs ({ 16, 403, 362, 0 }, Knob::Size::normal, { "gain", "ceiling", "clipAmount", "stereoLink" });
    putGroup ({ 392, 332, 160, 102 }, "Time");
    putKnobs ({ 396, 403, 152, 0 }, Knob::Size::normal, { "release", "lookahead" });
    putGroup ({ 562, 332, 206, 102 }, "");
    int y = 341;
    for (auto* id : { "autoRelease", "truePeak", "matchLoudness" }) { put (id, { 574, y, 182, 22 }); y += 30; }
}

void LimiterFace::refresh()
{
    DeviceFace::refresh();
    setUsed ("release", ! device.isOn ("autoRelease"));
}
}
