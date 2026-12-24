#include "FilterFace.h"
#include "dsp/devices/filter/FilterParameters.h"

namespace daw::ui
{
using dsp::filter::Model;
using dsp::filter::Type;

FilterFace::FilterFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (curve);
    addAndMakeVisible (sidechain);
    sidechain.setSwitch ("envSource", 0, 1);
    sidechain.setReasonWhenDisabled ("Turn Loudness first, so that the filter follows something");
    addSegments ("model");
    addChoice ("type");
    addChoice ("slope");
    addChoice ("polarity");
    addChoice ("envSource", "Follows");
    addChoice ("lfoShape");
    addChoice ("lfoDivision");
    addSwitch ("lfoSync", "In time");
    dynamic_cast<ParameterSwitch&> (control ("lfoSync")).setOnColor (device.color());
    addKnobs ({ { "cutoff", "Cutoff" }, { "resonance", "Resonance" }, { "drive", "Drive" }, { "morph", "Morph" }, { "bass", "Bass" }, { "damping", "Damping" }, { "keyTracking", "Follows keys" }, { "mix", "Mix" },
                { "envAmount", "Follows loudness" }, { "envAttack", "Attack" }, { "envRelease", "Release" }, { "lfoAmount", "Moves by itself" }, { "lfoRate", "Speed" } });
}

int FilterFace::arrangement() const                         { return 100 * device.choice ("model") + 10 * device.choice ("type") + (int) device.isOn ("lfoSync"); }

bool FilterFace::hasTypes() const
{
    const auto model = (Model) device.choice ("model");
    return model == Model::stateVariable || model == Model::ladder;
}

std::string_view FilterFace::ownKnob() const
{
    const auto model = (Model) device.choice ("model");
    if (model == Model::comb) return "damping";
    if (model == Model::formant || (Type) device.choice ("type") == Type::morph) return "morph";
    return model == Model::ladder ? "bass" : "";
}

void FilterFace::layOut (Page page, juce::Point<int> size)
{
    arranged = arrangement();
    const bool isFull = page == Page::full, isDocked = page == Page::docked;
    knob ("envAmount").setLabel (isFull ? "Amount" : isDocked ? "Loudness" : "Follows loudness");
    knob ("lfoAmount").setLabel (isFull ? "Amount" : isDocked ? "LFO" : "Moves by itself");
    knob ("morph").setLabel ((Model) device.choice ("model") == Model::formant ? "Vowel" : "Morph");

    const int x = isDocked ? 8 : 12, y = isDocked ? 36 : 48, models = isDocked ? 256 : 330;
    put ("model", { x, y, models, ParameterSegments::height });
    if (hasTypes() || isFull)
    {
        put ("type", { x + models + 8, y + 1, isDocked ? 106 : 110, 22 });
        put ("slope", { x + models + (isDocked ? 120 : 126), y + 1, isDocked ? 98 : 110, 22 });
    }
    if (! hasTypes() || isFull)
        if ((Model) device.choice ("model") == Model::comb || isFull) put ("polarity", { isFull ? x + models + 244 : x + models + 8, y + 1, 110, 22 });

    if (isDocked)
    {
        const int more = size.y - 300;
        sidechain.setWords ("Follows", "This track");
        putComponent (sidechain, { size.x - 158, 37, 150, 22 });
        putComponent (curve, { 8, 66, size.x - 16, 130 + more });
        putKnob ("cutoff", 46, 270 + more, Knob::Size::large, 76);
        const juce::Rectangle<int> row (86, 270 + more, size.x - 94, 0);
        if (ownKnob().empty()) putKnobs (row, Knob::Size::medium, { "resonance", "drive", "keyTracking", "envAmount", "lfoAmount", "mix" });
        else                   putKnobs (row, Knob::Size::medium, { "resonance", "drive", ownKnob(), "keyTracking", "envAmount", "lfoAmount", "mix" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (curve, { 12, 80, 776, 218 });
        putKnob ("cutoff", 72, 414, Knob::Size::hero, 110);
        putKnobs ({ 134, 414, 270, 0 }, Knob::Size::large, { "resonance", "drive", ownKnob() });
        putGroup ({ 412, 308, 376, 126 }, "What moves it");
        putKnob ("envAmount", 472, 406, Knob::Size::large, 110);
        putKnob ("lfoAmount", 588, 406, Knob::Size::large, 110);
        if (device.isOn ("lfoSync")) put ("lfoDivision", { 656, 356, 122, 22 }); else putKnob ("lfoRate", 717, 377, Knob::Size::medium, 90);
        put ("lfoSync", { 656, 402, 122, 22 });
        return;
    }

    putComponent (curve, { 12, 80, 776, 136 });
    putGroup ({ 12, 226, 776, 98 }, "Filter");
    putKnobs ({ 16, 295, 768, 0 }, Knob::Size::normal, { "cutoff", "resonance", "drive", "morph", "bass", "damping", "keyTracking" });
    putGroup ({ 12, 334, 400, 100 }, "Follows loudness");
    putKnobs ({ 16, 403, 228, 0 }, Knob::Size::normal, { "envAmount", "envAttack", "envRelease" });
    put ("envSource", { 250, 362, 152, 22 });
    sidechain.setWords ({}, "No track");
    putComponent (sidechain, { 250, 394, 152, 22 });
    putGroup ({ 422, 334, 366, 100 }, "Moves by itself");
    putKnobs ({ 426, 403, 150, 0 }, Knob::Size::normal, { "lfoAmount", "lfoRate" });
    put ("lfoShape", { 584, 362, 194, 22 });
    put ("lfoSync", { 584, 394, 74, 22 });
    put ("lfoDivision", { 664, 394, 114, 22 });
}

void FilterFace::refresh()
{
    if (arrangement() != arranged && getWidth() > 0) resized();
    DeviceFace::refresh();
    sidechain.refresh();

    const auto model = (Model) device.choice ("model");
    const bool isMorph = (hasTypes() && (Type) device.choice ("type") == Type::morph) || model == Model::formant;
    for (auto* id : { "type", "slope" }) setUsed (id, hasTypes());
    setUsed ("polarity", model == Model::comb);
    setUsed ("morph", isMorph);
    setUsed ("bass", model == Model::ladder);
    setUsed ("damping", model == Model::comb);

    const bool hasEnvelope = device.value ("envAmount") != 0.0f, hasLfo = device.value ("lfoAmount") > 0.0f, isSynced = device.isOn ("lfoSync");
    for (auto* id : { "envAttack", "envRelease", "envSource" }) setUsed (id, hasEnvelope);
    for (auto* id : { "lfoShape", "lfoSync" }) setUsed (id, hasLfo);
    setUsed ("lfoRate", hasLfo && ! isSynced);
    setUsed ("lfoDivision", hasLfo && isSynced);
    sidechain.setEnabled (hasEnvelope);
}
}
