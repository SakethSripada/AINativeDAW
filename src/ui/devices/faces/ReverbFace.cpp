#include "ReverbFace.h"
#include "ui/devices/faces/ParameterTiles.h"

namespace daw::ui
{
namespace
{
/** A space of each kind as a line drawing. */
void drawSpace (juce::Graphics& g, int kind, juce::Point<float> c)
{
    juce::Path outer, inner;
    switch ((dsp::reverb::Mode) kind)
    {
        case dsp::reverb::Mode::room:
            outer.addRectangle (c.x - 10.0f, c.y - 7.0f, 20.0f, 14.0f);
            inner.addRectangle (c.x - 4.0f, c.y - 3.0f, 8.0f, 6.0f);
            break;
        case dsp::reverb::Mode::hall:
            for (auto [path, r] : { std::pair { &outer, 10.0f }, std::pair { &inner, 5.0f } })
            {
                path->startNewSubPath (c.x - r, c.y + 9.0f);
                path->lineTo (c.x - r, c.y + 1.0f);
                path->addCentredArc (c.x, c.y + 1.0f, r, r, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
                path->lineTo (c.x + r, c.y + 9.0f);
                path->closeSubPath();
            }
            break;
        case dsp::reverb::Mode::plate:
            outer.addQuadrilateral (c.x - 11.0f, c.y + 3.0f, c.x - 4.0f, c.y - 7.0f, c.x + 11.0f, c.y - 3.0f, c.x + 4.0f, c.y + 7.0f);
            inner.startNewSubPath (c.x - 4.0f, c.y - 0.5f);
            inner.lineTo (c.x + 4.0f, c.y + 1.0f);
            break;
        case dsp::reverb::Mode::ambient:
            for (float r : { 6.5f, 3.0f }) inner.addEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c));
            outer.addEllipse (juce::Rectangle<float> (20.0f, 20.0f).withCentre (c));
            break;
    }
    g.strokePath (outer, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.strokePath (inner, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}

ReverbFace::ReverbFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (space);
    addAndMakeVisible (tail);
    addAndMakeVisible (modes);
    addAndMakeVisible (duck);
    duck.setArcColor (device.color());
    add (std::make_unique<ParameterTiles> (device, "mode", 2, drawSpace));
    addSwitch ("freeze", "Freeze");
    addSwitch ("predelaySync", "In time");
    addChoice ("predelayNote", "Predelay");
    for (auto* id : { "freeze", "predelaySync" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addChoice ("shimmerPitch");
    addSlider ("duck", "Duck");
    addSlider ("duckRelease", "Duck release");
    addKnobs ({ { "decay", "Decay" }, { "size", "Size" }, { "predelay", "Predelay" }, { "early", "First echoes" }, { "diffusion", "Diffusion" }, { "mix", "Mix" },
                { "lowDecay", "Lows" }, { "lowFreq", "Below" }, { "highDecay", "Highs" }, { "highFreq", "Above" }, { "lowCut", "Low cut" }, { "highCut", "Brightness" },
                { "modulationRate", "Rate" }, { "modulationDepth", "Movement" }, { "shimmer", "Shimmer" }, { "shimmerTone", "Tone" } });
}

void ReverbFace::layOut (Page page, juce::Point<int> size)
{
    const bool isFull = page == Page::full;
    space.setHasLabels (page == Page::simple);
    knob ("highCut").setLabel (isFull ? "High cut" : "Brightness");
    knob ("modulationDepth").setLabel (isFull ? "Depth" : "Movement");
    knob ("shimmer").setLabel (page == Page::docked ? "Shimmer" : "Amount");

    if (page == Page::docked)
    {
        const int more = size.y - 300, names = 270 + more;
        putComponent (modes, { 8, 36, size.x - 90, ParameterSegments::height });
        put ("freeze", { size.x - 74, 37, 66, 22 });
        putComponent (space, { 8, 66, size.x - 16, 130 + more });
        putKnob ("decay", 44, names, Knob::Size::large, 76);
        putKnobs ({ 82, names, size.x - 88, 0 }, Knob::Size::medium, { "size", "predelay", "highCut", "shimmer", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (space, { 12, 48, 736, 250 });
        put ("mode", { 12, 312, 126, 118 });
        putKnob ("decay", 196, 412, Knob::Size::hero, 108);
        putKnobs ({ 250, 412, 376, 0 }, Knob::Size::large, { "size", "predelay", "highCut", "modulationDepth", "" });
        putComponent (duck, { 551, 412 - ParameterKnob::nameLine (Knob::Size::large), 75, ParameterKnob::heightFor (Knob::Size::large) });
        putGroup ({ 636, 308, 112, 126 }, "Shimmer");
        putKnob ("shimmer", 692, 383, Knob::Size::medium, 90);
        put ("shimmerPitch", { 644, 407, 96, 22 });
        return;
    }

    putComponent (space, { 12, 48, 360, 146 });
    putComponent (tail, { 382, 48, 366, 146 });
    putGroup ({ 12, 204, 360, 96 }, "Space");
    putKnobs ({ 16, 272, 352, 0 }, Knob::Size::normal, { "decay", "size", "predelay", "early", "diffusion" });
    putGroup ({ 382, 204, 366, 96 }, "Decay of lows and highs");
    putKnobs ({ 386, 272, 358, 0 }, Knob::Size::normal, { "lowDecay", "lowFreq", "highDecay", "highFreq" });

    putGroup ({ 12, 310, 284, 120 }, "Character");
    putComponent (modes, { 20, 336, 268, ParameterSegments::height });
    put ("predelaySync", { 20, 368, 60, 22 });
    put ("predelayNote", { 88, 368, 126, 22 });
    put ("freeze", { 222, 368, 66, 22 });
    put ("duck", { 20, 400, 130, ParameterSlider::height });
    put ("duckRelease", { 158, 400, 130, ParameterSlider::height });
    putGroup ({ 306, 310, 152, 120 }, "Shimmer");
    putKnobs ({ 310, 378, 144, 0 }, Knob::Size::normal, { "shimmer", "shimmerTone" });
    put ("shimmerPitch", { 314, 402, 136, 22 });
    putGroup ({ 468, 310, 280, 120 }, "Tone and movement");
    putKnobs ({ 472, 386, 272, 0 }, Knob::Size::normal, { "lowCut", "highCut", "modulationRate", "modulationDepth" });
}

void ReverbFace::refresh()
{
    DeviceFace::refresh();
    if (modes.isVisible()) modes.refresh();
    if (duck.isVisible()) duck.refresh();

    const bool isSynced = device.isOn ("predelaySync");
    setUsed ("predelay", ! isSynced);
    setUsed ("predelayNote", isSynced);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);
    for (auto* id : { "shimmerPitch", "shimmerTone" }) setUsed (id, device.value ("shimmer") > 0.0f);
    setUsed ("lowFreq", device.value ("lowDecay") != 1.0f);
    setUsed ("highFreq", device.value ("highDecay") != 1.0f);
}
}
