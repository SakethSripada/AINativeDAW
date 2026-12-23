#include "WavetablePages.h"

namespace daw::ui
{
void PrefixedPage::placeRow (juce::Rectangle<int> row, std::initializer_list<const char*> names)
{
    const int each = row.getWidth() / (int) names.size();
    for (auto* name : names)
    {
        const auto cell = row.removeFromLeft (each);
        place (id (name), cell.withSizeKeepingCentre (juce::jmax (ParameterKnob::cellWidth, juce::jmin (each, 72)), ParameterKnob::cellHeight).withY (row.getY()));
    }
}

//==============================================================================
OscillatorPage::OscillatorPage (ShownDevice& d, int number) : PrefixedPage (d, "osc" + std::to_string (number) + "."), table (d, number)
{
    addAndMakeVisible (table);
    addSwitch (id ("on"), "On");
    for (auto* name : { "table", "warpMode", "modMode", "modSource" }) addChoice (id (name));
    addChoice (id ("route"), "To");
    for (auto [name, label] : { std::pair { "position", "Position" }, std::pair { "warp", "Warp" }, std::pair { "modAmount", "Mod" }, std::pair { "level", "Level" },
                                std::pair { "octave", "Octave" }, std::pair { "semitones", "Semi" }, std::pair { "fine", "Fine" },
                                std::pair { "unison", "Unison" }, std::pair { "detune", "Detune" }, std::pair { "blend", "Blend" }, std::pair { "spread", "Spread" } }) addKnob (name, label);
    for (auto [name, label] : { std::pair { "pan", "Pan" }, std::pair { "phase", "Phase" }, std::pair { "randomPhase", "Random" },
                                std::pair { "detuneCurve", "Curve" }, std::pair { "positionSpread", "Pos spread" }, std::pair { "warpSpread", "Warp spread" } }) addSlider (id (name), label);
}

void OscillatorPage::refresh()
{
    ControlGroup::refresh();
    table.refresh();

    const bool isWarped = device.choice (id ("warpMode")) != 0, isModulated = device.choice (id ("modMode")) != 0, isThick = device.value (id ("unison")) > 1.5f;
    setUsed (id ("warp"), isWarped);
    for (auto* name : { "modAmount", "modSource" }) setUsed (id (name), isModulated);
    for (auto* name : { "detune", "blend", "spread", "detuneCurve", "positionSpread" }) setUsed (id (name), isThick);
    setUsed (id ("warpSpread"), isThick && isWarped);
}

void OscillatorPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    place (id ("table"), top.removeFromLeft (150));
    place (id ("route"), top.removeFromRight (140));
    area.removeFromTop (6);

    auto middle = area.removeFromTop (90);
    table.setBounds (middle.removeFromLeft (170));
    middle.removeFromLeft (8);
    placeRow (middle.removeFromTop (ParameterKnob::cellHeight), { "position", "warp", "modAmount", "level" });
    const int third = middle.getWidth() / 3;
    middle.removeFromTop (6);
    place (id ("warpMode"), middle.removeFromLeft (third).withTrimmedRight (size::gap));
    place (id ("modMode"), middle.removeFromLeft (third).withTrimmedRight (size::gap));
    place (id ("modSource"), middle);

    area.removeFromTop (6);
    placeRow (area.removeFromTop (ParameterKnob::cellHeight), { "octave", "semitones", "fine", "unison", "detune", "blend", "spread" });
    area.removeFromTop (2);

    const auto sliders = [&] (std::initializer_list<const char*> names)
    {
        auto row = area.removeFromTop (16);
        const int each = row.getWidth() / 3;
        for (auto* name : names) place (id (name), row.removeFromLeft (each).withTrimmedRight (size::gap));
        area.removeFromTop (3);
    };
    sliders ({ "pan", "phase", "randomPhase" });
    sliders ({ "detuneCurve", "positionSpread", "warpSpread" });
}

//==============================================================================
SubAndNoisePage::SubAndNoisePage (ShownDevice& d) : ControlGroup (d)
{
    addKnobs ({ { "sub.level", "Level" }, { "sub.octave", "Octave" }, { "noise.level", "Level" }, { "noise.keyTracking", "Key track" } });
    addChoice ("sub.wave", "Wave");
    addChoice ("sub.route", "To");
    addChoice ("noise.type", "Colour");
    addChoice ("noise.route", "To");
}

void SubAndNoisePage::resized()
{
    clearHeadings();
    const auto section = [this] (const char* heading, juce::Rectangle<int> area, std::initializer_list<std::string_view> knobs, const char* choice, const char* route)
    {
        addHeading (heading, area.removeFromTop (headingHeight + 4));
        placeKnobs (area.removeFromLeft (140), knobs);
        area.removeFromLeft (12);
        for (auto* id : { choice, route })
        {
            dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (50);
            place (id, area.removeFromTop (size::controlHeight).withWidth (190));
            area.removeFromTop (6);
        }
    };
    section ("Sub", getLocalBounds().withHeight (90), { "sub.level", "sub.octave" }, "sub.wave", "sub.route");
    section ("Noise", getLocalBounds().withTrimmedTop (104).withHeight (90), { "noise.level", "noise.keyTracking" }, "noise.type", "noise.route");
}

//==============================================================================
SynthFilterPage::SynthFilterPage (ShownDevice& d, int number) : PrefixedPage (d, "filter" + std::to_string (number) + "."), curve (d, number)
{
    addAndMakeVisible (curve);
    addSwitch (id ("on"), "On");
    addChoice (id ("type"));
    for (auto [name, label] : { std::pair { "cutoff", "Cutoff" }, std::pair { "resonance", "Reso" }, std::pair { "drive", "Drive" }, std::pair { "morph", "Morph" },
                                std::pair { "keyTracking", "Key track" }, std::pair { "mix", "Mix" } }) addKnob (name, label);
}

void SynthFilterPage::refresh()
{
    ControlGroup::refresh();
    curve.refresh();
}

void SynthFilterPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    place (id ("type"), top.withWidth (130));
    area.removeFromTop (6);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "morph", "keyTracking", "mix" });
    area.removeFromBottom (2);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "cutoff", "resonance", "drive" });
    area.removeFromBottom (4);
    curve.setBounds (area);
}

//==============================================================================
VoicePage::VoicePage (ShownDevice& d) : ControlGroup (d)
{
    addChoice ("mode", "Play");
    addChoice ("priority", "Priority");
    addChoice ("filter.routing", "Filters");
    addChoice ("glideMode", "Glide");
    addChoice ("glideScaling", "Time is");
    addSlider ("voices", "Voices");
    addKnobs ({ { "glideTime", "Glide" }, { "glideCurve", "Curve" }, { "velocity", "Velocity" }, { "level", "Level" } });
}

void VoicePage::refresh()
{
    ControlGroup::refresh();
    const bool isPoly = device.choice ("mode") == 0, glides = device.choice ("glideMode") != 0;
    setUsed ("voices", isPoly);
    setUsed ("priority", ! isPoly);
    for (auto* id : { "glideTime", "glideCurve", "glideScaling" }) setUsed (id, glides);
}

void VoicePage::resized()
{
    auto area = getLocalBounds();
    place ("voices", area.removeFromTop (ParameterSlider::height));
    area.removeFromTop (5);
    for (auto* id : { "mode", "priority", "filter.routing", "glideMode", "glideScaling" })
    {
        dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (56);
        place (id, area.removeFromTop (size::controlHeight));
        area.removeFromTop (3);
    }
    placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), { "glideTime", "glideCurve", "velocity", "level" });
}

//==============================================================================
SynthEnvelopePage::SynthEnvelopePage (ShownDevice& d, int number)
    : PrefixedPage (d, "env" + std::to_string (number) + "."),
      editor (d, { id ("delay"), id ("attack"), id ("hold"), id ("decay"), id ("sustain"), id ("release"), id ("attackCurve"), id ("decayCurve") })
{
    addAndMakeVisible (editor);
    for (auto [name, label] : { std::pair { "delay", "Delay" }, std::pair { "attack", "Attack" }, std::pair { "hold", "Hold" }, std::pair { "decay", "Decay" },
                                std::pair { "sustain", "Sustain" }, std::pair { "release", "Release" } }) addKnob (name, label);
    addSlider (id ("attackCurve"), "Attack curve");
    addSlider (id ("decayCurve"), "Decay curve");
}

void SynthEnvelopePage::refresh()
{
    ControlGroup::refresh();
    editor.refresh();
}

void SynthEnvelopePage::resized()
{
    auto area = getLocalBounds();
    auto curves = area.removeFromBottom (18);
    place (id ("attackCurve"), curves.removeFromLeft (curves.getWidth() / 2 - 2));
    place (id ("decayCurve"), curves.withTrimmedLeft (4));
    area.removeFromBottom (4);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "delay", "attack", "hold", "decay", "sustain", "release" });
    area.removeFromBottom (6);
    editor.setBounds (area);
}

//==============================================================================
SynthLfoPage::SynthLfoPage (ShownDevice& d, int number) : PrefixedPage (d, "lfo" + std::to_string (number) + "."), display (d, number)
{
    addAndMakeVisible (display);
    for (auto* name : { "shape", "mode", "sync", "length" }) addChoice (id (name));
    for (auto [name, label] : { std::pair { "rate", "Rate" }, std::pair { "phase", "Phase" }, std::pair { "delay", "Delay" }, std::pair { "rise", "Rise" },
                                std::pair { "smoothing", "Smooth" }, std::pair { "steps", "Steps" } }) addKnob (name, label);
}

void SynthLfoPage::refresh()
{
    ControlGroup::refresh();
    display.refresh();

    const bool isSynced = device.choice (id ("sync")) == 1;
    const auto shape = (dsp::LfoShape) device.choice (id ("shape"));
    setUsed (id ("rate"), ! isSynced);
    setUsed (id ("length"), isSynced);
    setUsed (id ("steps"), shape == dsp::LfoShape::steps || shape == dsp::LfoShape::points);
}

void SynthLfoPage::resized()
{
    auto area = getLocalBounds();
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "rate", "phase", "delay", "rise", "smoothing", "steps" });
    area.removeFromBottom (6);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    display.setBounds (area);

    const int each = (choices.getWidth() - 40) / 4;
    place (id ("shape"), choices.removeFromLeft (each + 40).withTrimmedRight (size::gap));
    for (auto* name : { "mode", "sync" }) place (id (name), choices.removeFromLeft (each).withTrimmedRight (size::gap));
    place (id ("length"), choices);
}

//==============================================================================
MacroPage::MacroPage (ShownDevice& d) : ControlGroup (d)
{
    addKnobs ({ { "macro1", "Macro 1" }, { "macro2", "Macro 2" }, { "macro3", "Macro 3" }, { "macro4", "Macro 4" },
                { "macro5", "Macro 5" }, { "macro6", "Macro 6" }, { "macro7", "Macro 7" }, { "macro8", "Macro 8" } });
}

void MacroPage::resized()
{
    placeKnobs (getLocalBounds().withTrimmedTop (16).withHeight (ParameterKnob::cellHeight), { "macro1", "macro2", "macro3", "macro4" });
    placeKnobs (getLocalBounds().withTrimmedTop (96).withHeight (ParameterKnob::cellHeight), { "macro5", "macro6", "macro7", "macro8" });
}
}
