#include "ResonanceFace.h"

namespace daw::ui
{
ResonanceFace::ResonanceFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (picture);
    addAndMakeVisible (sidechain);
    addKnobs ({ { "depth", "Depth" }, { "tolerance", "Tolerance" }, { "maxCut", "At most" }, { "attack", "Attack" }, { "release", "Release" },
                { "lowEdge", "From" }, { "highEdge", "To" }, { "focusFreq", "Focus at" }, { "focus", "Focus" }, { "mix", "Mix" } });
    addSegments ("detail");
    addSwitch ("removed", "Hear what is taken");
    dynamic_cast<ParameterSwitch&> (control ("removed")).setOnColor (color::reduction);
}

void ResonanceFace::layOut (Page page, juce::Point<int> size)
{
    picture.setHasLabels (page != Page::docked);

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("detail", { 8, 36, 210, ParameterSegments::height });
        put ("removed", { size.x - 142, 37, 134, 22 });
        sidechain.setWords ("Listens to", "This track");
        putComponent (sidechain, { 228, 37, size.x - 380, 22 });
        putComponent (picture, { 8, 66, size.x - 16, 144 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "depth", "tolerance", "maxCut", "attack", "release", "focus", "mix" });
        return;
    }

    put ("detail", { 12, 48, 260, ParameterSegments::height });
    put ("removed", { 668, 48, 140, 24 });
    sidechain.setWords ("Listens to", "This track");
    putComponent (sidechain, { 400, 48, 250, 24 });

    if (page == Page::simple)
    {
        putComponent (picture, { 12, 80, 796, 244 });
        putKnob ("depth", 72, 434, Knob::Size::hero, 110);
        putKnobs ({ 134, 434, 674, 0 }, Knob::Size::large, { "tolerance", "maxCut", "attack", "release", "focus" });
        return;
    }

    putComponent (picture, { 12, 80, 796, 168 });
    putGroup ({ 12, 258, 393, 98 }, "How much");
    putKnobs ({ 16, 327, 385, 0 }, Knob::Size::normal, { "depth", "tolerance", "maxCut" });
    putGroup ({ 415, 258, 393, 98 }, "How fast");
    putKnobs ({ 419, 327, 385, 0 }, Knob::Size::normal, { "attack", "release" });
    putGroup ({ 12, 366, 796, 98 }, "Where it works");
    putKnobs ({ 16, 435, 788, 0 }, Knob::Size::normal, { "lowEdge", "highEdge", "focusFreq", "focus" });
}

void ResonanceFace::refresh()
{
    DeviceFace::refresh();
    sidechain.refresh();
    setUsed ("focusFreq", device.value ("focus") != 0.0f);
}
}
