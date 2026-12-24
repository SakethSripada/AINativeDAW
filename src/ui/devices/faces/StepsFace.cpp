#include "StepsFace.h"

namespace daw::ui
{
StepsFace::StepsFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (rows);
    addChoice ("rate", "Each step");
    addKnobs ({ { "swing", "Swing" }, { "gate", "Length" }, { "smoothing", "Glide" }, { "fade", "Soft cuts" }, { "resonance", "Resonance" }, { "mix", "Mix" } });
    for (auto* id : { "volumeDepth", "filterDepth", "panDepth", "pitchDepth" }) addSlider (id, "Depth");
}

void StepsFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("rate", { 8, 36, 190, 22 });
        putComponent (rows, { 8, 64, size.x - 16, 148 + more });
        putKnobs ({ 8, 271 + more, size.x - 16, 0 }, Knob::Size::medium, { "swing", "gate", "smoothing", "fade", "resonance", "mix" });
        return;
    }

    put ("rate", { 12, 48, 210, 24 });

    if (page == Page::simple)
    {
        putComponent (rows, { 12, 80, 856, 268 });
        putKnobs ({ 12, 428, 856, 0 }, Knob::Size::large, { "swing", "gate", "smoothing", "fade", "resonance" });
        return;
    }

    const juce::Rectangle<int> area (12, 80, 744, 268);
    putComponent (rows, area);
    int row = 0;
    for (auto* id : { "volumeDepth", "filterDepth", "panDepth", "pitchDepth" })
    {
        put (id, { 766, area.getY() + StepRows::rowIn ({ area.getWidth(), area.getHeight() }, row++).getCentreY() - ParameterSlider::height / 2, 102, ParameterSlider::height });
    }
    putGroup ({ 12, 358, 423, 98 }, "Time");
    putKnobs ({ 16, 427, 415, 0 }, Knob::Size::normal, { "swing", "gate" });
    putGroup ({ 445, 358, 423, 98 }, "Between the steps");
    putKnobs ({ 449, 427, 415, 0 }, Knob::Size::normal, { "smoothing", "fade", "resonance" });
}

void StepsFace::paint (juce::Graphics& g)
{
    DeviceFace::paint (g);
    if (page() == Page::docked) return;
    g.setColour (color::text3);
    drawText (g, "Draw into the rows. The name of a row opens its length, random steps and more.", TextStyle::small, juce::Rectangle<int> (240, 48 - windowTop, getWidth() - 252, 24), juce::Justification::centredRight);
}

void StepsFace::refresh()
{
    DeviceFace::refresh();
    rows.refresh();
}
}
