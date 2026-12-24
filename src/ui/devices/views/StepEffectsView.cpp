#include "StepEffectsView.h"

namespace daw::ui
{
StepEffectsView::StepEffectsView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (rows);
    addChoice ("rate", "Step");
    addKnobs ({ { "swing", "Swing" }, { "gate", "Gate" }, { "smoothing", "Smooth" }, { "fade", "Fade" }, { "resonance", "Reso" }, { "mix", "Mix" }, { "output", "Output" } });
    addSlider ("volumeDepth", "Volume");
    addSlider ("filterDepth", "Filter");
    addSlider ("panDepth", "Pan");
    addSlider ("pitchDepth", "Pitch");
}

void StepEffectsView::refresh()
{
    DeviceView::refresh();
    rows.refresh();
}

void StepEffectsView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin).withHeight (DeviceView::height - 2 * margin);
    auto right = area.removeFromRight (200);
    area.removeFromRight (columnGap);
    rows.setBounds (area);

    place ("rate", right.removeFromTop (size::controlHeight));
    right.removeFromTop (8);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "swing", "gate", "smoothing" });
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "fade", "resonance", "mix" });

    auto bottom = right.removeFromBottom (headingHeight + 4 * 18);
    place ("output", bottom.removeFromRight (ParameterKnob::cellWidth).withTrimmedTop (headingHeight));
    bottom.removeFromRight (size::gap);
    addHeading ("Depth", bottom.removeFromTop (headingHeight));
    for (auto* id : { "volumeDepth", "filterDepth", "panDepth", "pitchDepth" }) place (id, bottom.removeFromTop (18).withTrimmedBottom (1));
}
}
