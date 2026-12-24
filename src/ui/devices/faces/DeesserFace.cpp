#include "DeesserFace.h"

namespace daw::ui
{
DeesserFace::DeesserFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (curve);
    addAndMakeVisible (waves);
    addKnobs ({ { "threshold", "Threshold" }, { "range", "At most" }, { "low", "From" }, { "high", "Up to" }, { "mix", "Mix" } });
    addSegments ("mode");
    addChoice ("lookahead", "Looks ahead");
    addSwitch ("listen", "Hear the hiss");
    dynamic_cast<ParameterSwitch&> (control ("listen")).setOnColor (color::reduction);
}

void DeesserFace::layOut (Page page, juce::Point<int> size)
{
    curve.setHasLabels (page != Page::docked);

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("mode", { 8, 36, 330, ParameterSegments::height });
        put ("listen", { size.x - 122, 37, 114, 22 });
        putComponent (curve, { 8, 66, 286, 144 + more });
        putComponent (waves, { 302, 66, size.x - 310, 144 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "threshold", "range", "low", "high", "mix" });
        return;
    }

    put ("mode", { 12, 48, 380, ParameterSegments::height });
    put ("listen", { 648, 48, 120, 24 });

    if (page == Page::simple)
    {
        putComponent (curve, { 12, 80, 470, 226 });
        putComponent (waves, { 492, 80, 276, 226 });
        putKnob ("threshold", 72, 416, Knob::Size::hero, 110);
        putKnobs ({ 140, 416, 380, 0 }, Knob::Size::large, { "range", "low", "high" });
        put ("lookahead", { 580, 370, 188, 24 });
        return;
    }

    putComponent (curve, { 12, 80, 470, 240 });
    putComponent (waves, { 492, 80, 276, 240 });
    putGroup ({ 12, 332, 270, 102 }, "How much");
    putKnobs ({ 16, 403, 262, 0 }, Knob::Size::normal, { "threshold", "range" });
    putGroup ({ 292, 332, 270, 102 }, "Where the hiss is");
    putKnobs ({ 296, 403, 262, 0 }, Knob::Size::normal, { "low", "high" });
    putGroup ({ 572, 332, 196, 102 }, "Time");
    put ("lookahead", { 582, 372, 176, 22 });
}
}
