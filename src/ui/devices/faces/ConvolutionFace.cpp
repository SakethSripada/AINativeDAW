#include "ConvolutionFace.h"

namespace daw::ui
{
ConvolutionFace::ConvolutionFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (picture);
    addAndMakeVisible (file);
    file.onClick = [this] { picture.ownFile().showMenu (*this); };
    addChoice ("space");
    addSwitch ("reverse", "Backward");
    addSwitch ("trueStereo", "True stereo");
    addSwitch ("predelaySync", "In time");
    addChoice ("predelayNote");
    for (auto* id : { "reverse", "trueStereo", "predelaySync" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addKnobs ({ { "size", "Size" }, { "decay", "Decay" }, { "attack", "Fade in" }, { "length", "End" }, { "lowDecay", "Low decay" }, { "highDecay", "High decay" }, { "predelay", "Gap before" },
                { "modulationRate", "Speed" }, { "modulationDepth", "Drift" }, { "lowCut", "Low cut" }, { "lowGain", "Lows" }, { "highGain", "Highs" }, { "highCut", "High cut" },
                { "duck", "Ducking" }, { "duckRelease", "Back in" }, { "mix", "Mix" } });
}

void ConvolutionFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        picture.setHasLabels (false);
        put ("space", { 8, 36, 190, 22 });
        putComponent (file, { 204, 36, 80, 22 });
        put ("reverse", { size.x - 86, 36, 78, 22 });
        putComponent (picture, { 8, 64, size.x - 16, 146 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "size", "decay", "predelay", "lowCut", "highCut", "duck", "mix" });
        return;
    }

    picture.setHasLabels (true);
    put ("space", { 12, 48, 230, 24 });
    putComponent (file, { 250, 48, 90, 24 });
    put ("trueStereo", { 604, 48, 88, 24 });
    put ("reverse", { 700, 48, 88, 24 });

    if (page == Page::simple)
    {
        putComponent (picture, { 12, 80, 776, 232 });
        putKnob ("decay", 72, 424, Knob::Size::hero, 110);
        putKnobs ({ 134, 424, 654, 0 }, Knob::Size::large, { "size", "predelay", "lowCut", "highCut", "duck" });
        return;
    }

    putComponent (picture, { 12, 80, 776, 150 });
    putGroup ({ 12, 240, 388, 100 }, "Space");
    putKnobs ({ 16, 311, 380, 0 }, Knob::Size::normal, { "size", "decay", "lowDecay", "highDecay", "attack", "length" });
    putGroup ({ 410, 240, 186, 100 }, "Gap before the space");
    putKnobs ({ 414, 311, 84, 0 }, Knob::Size::normal, { "predelay" });
    put ("predelaySync", { 500, 270, 86, 22 });
    put ("predelayNote", { 500, 300, 86, 22 });
    putGroup ({ 606, 240, 182, 100 }, "Slow drift");
    putKnobs ({ 610, 311, 174, 0 }, Knob::Size::normal, { "modulationDepth", "modulationRate" });

    putGroup ({ 12, 350, 388, 100 }, "Tone of the space");
    putKnobs ({ 16, 421, 380, 0 }, Knob::Size::normal, { "lowCut", "lowGain", "highGain", "highCut" });
    putGroup ({ 410, 350, 378, 100 }, "Makes room for the dry sound");
    putKnobs ({ 414, 421, 250, 0 }, Knob::Size::normal, { "duck", "duckRelease" });
}

void ConvolutionFace::refresh()
{
    DeviceFace::refresh();
    const bool isSynced = device.isOn ("predelaySync");
    setUsed ("space", ! picture.ownFile().isUsed());
    setUsed ("predelay", ! isSynced);
    setUsed ("predelayNote", isSynced);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);
}
}
