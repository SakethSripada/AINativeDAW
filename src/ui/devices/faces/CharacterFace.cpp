#include "CharacterFace.h"

namespace daw::ui
{
namespace
{
juce::String spanText (double seconds)
{
    if (seconds < 0.001) return juce::String (juce::roundToInt (seconds * 1.0e6)) + juce::String::fromUTF8 (" \xc2\xb5s");
    if (seconds < 1.0)   return (seconds < 0.01 ? juce::String (seconds * 1000.0, 1) : juce::String (juce::roundToInt (seconds * 1000.0))) + " ms";
    return juce::String (seconds, 1) + " s";
}

/** What is said of a model, and the light behind its meter. */
struct Model { const char* about; juce::uint32 light; };

constexpr std::array<Model, dsp::CharacterParameters::numModels> models
{{
    { "Gentle, and lets go in two steps", 0xfff0dfb4 },
    { "Fast, and rough when it works hard", 0xffcfdde2 },
    { "Presses harder the louder it gets", 0xfff2bf72 },
    { "Clean, and holds a mix together", 0xffd9e3c4 }
}};
}

CharacterFace::CharacterFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &needle, &history, &curve, &sidechain }) addAndMakeVisible (c);
    addSegments ("model");
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("autoMakeup", "Auto makeup");
    for (auto* id : { "autoMakeup", "autoRelease" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addKnobs ({ { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "attackTime", "Attack" }, { "releaseTime", "Release" }, { "color", "Color" }, { "makeup", "Makeup" },
                { "sidechainLowCut", "Low cut" }, { "stereoLink", "Link" }, { "mix", "Mix" } });
}

void CharacterFace::layOut (Page page, juce::Point<int> size)
{
    about = {};

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        history.setHasLabels (false);
        put ("model", { 8, 36, 270, ParameterSegments::height });
        sidechain.setWords ("Sidechain", "Nothing");
        putComponent (sidechain, { 290, 37, size.x - 298, 22 });
        putPair (history, needle, { 8, 66, size.x - 16, 144 + more }, { 192, 176 });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "threshold", "ratio", "attackTime", "releaseTime", "color", "makeup", "mix" });
        return;
    }

    history.setHasLabels (page == Page::simple);
    put ("model", { 12, 48, 380, ParameterSegments::height });
    about = juce::Rectangle<int> (404, 48, 384, 24).translated (0, -windowTop);

    if (page == Page::simple)
    {
        putComponent (needle, { 12, 80, 330, 232 });
        putComponent (history, { 352, 80, 436, 232 });
        putKnob ("threshold", 72, 424, Knob::Size::hero, 110);
        putKnobs ({ 134, 424, 520, 0 }, Knob::Size::large, { "ratio", "attackTime", "releaseTime", "color", "makeup" });
        putGroup ({ 664, 330, 124, 120 }, "Sidechain");
        sidechain.setWords ({}, "Nothing");
        putComponent (sidechain, { 674, 358, 104, 22 });
        put ("autoMakeup", { 674, 388, 104, 22 });
        put ("autoRelease", { 674, 416, 104, 22 });
        return;
    }

    putComponent (needle, { 12, 80, 232, 158 });
    putComponent (history, { 254, 80, 366, 158 });
    putComponent (curve, { 630, 80, 158, 158 });

    putGroup ({ 12, 248, 383, 98 }, "Level");
    putKnobs ({ 16, 317, 256, 0 }, Knob::Size::normal, { "threshold", "ratio", "color", "makeup" });
    put ("autoMakeup", { 278, 288, 108, 22 });
    putGroup ({ 405, 248, 383, 98 }, "Time");
    putKnobs ({ 409, 317, 230, 0 }, Knob::Size::normal, { "attackTime", "releaseTime" });
    put ("autoRelease", { 654, 288, 120, 22 });
    putGroup ({ 12, 356, 776, 98 }, "What it listens to");
    sidechain.setWords ("Sound", "This track");
    putComponent (sidechain, { 24, 396, 230, 22 });
    putKnobs ({ 300, 425, 480, 0 }, Knob::Size::normal, { "sidechainLowCut", "stereoLink" });
}

void CharacterFace::refresh()
{
    DeviceFace::refresh();
    sidechain.refresh();

    const auto cell = cellOf (device);
    const auto& model = models[(std::size_t) cell.model];
    setUsed ("autoRelease", cell.model != dsp::CharacterParameters::optical);
    needle.setFace (juce::Colour (model.light), "turned down");

    const auto times = "Down in " + spanText (dsp::GainCell::attackSeconds (cell)) + ", back in " + spanText (dsp::GainCell::releaseSeconds (cell))
                     + (cell.isReleaseAutomatic || cell.model == dsp::CharacterParameters::optical ? ", then slowly" : "");
    if (shownAbout != model.about || shownTimes != times)
    {
        shownAbout = model.about;
        shownTimes = times;
        repaint (about);
    }
}

void CharacterFace::paint (juce::Graphics& g)
{
    DeviceFace::paint (g);
    if (about.isEmpty()) return;
    g.setColour (color::text2);
    drawText (g, shownAbout, TextStyle::small, about);
    g.setColour (color::text);
    drawText (g, shownTimes, TextStyle::small, about, juce::Justification::centredRight);
}
}
