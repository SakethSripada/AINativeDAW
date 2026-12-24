#include "EqBandCard.h"
#include <array>
#include <cmath>

namespace daw::ui
{
using dsp::eq::BandType;

EqBandCard::EqBandCard (ShownDevice& d, int b) : ControlGroup (d), band (b), typeMenu (d, idOf ("type"), {})
{
    addKnobs ({ { idOf ("freq"), "Frequency" }, { idOf ("gain"), "Gain" }, { idOf ("q"), "Width" }, { idOf ("dynamicRange"), "Reacts" }, { idOf ("threshold"), "Above" } });
    add (std::make_unique<EqShapes> (d, idOf ("type"), EqGraph::colorOf (b)));
    addSwitch (idOf ("on"), "On");
    addSwitch (idOf ("solo"), "Listen");
    addSwitch (idOf ("autoThreshold"), "Auto");
    for (auto* id : { "on", "solo", "autoThreshold" }) dynamic_cast<ParameterSwitch&> (control (idOf (id))).setOnColor (EqGraph::colorOf (b));
    addSlider (idOf ("attack"), "Attack");
    addSlider (idOf ("release"), "Release");
    addChoice (idOf ("detector"), "Hears");
    addChoice (idOf ("slope"));
    addChoice (idOf ("channel"), "Applies to");
    dynamic_cast<ParameterChoice&> (control (idOf ("channel"))).setLabelWidth (66);
    dynamic_cast<ParameterChoice&> (control (idOf ("detector"))).setLabelWidth (44);
    addChildComponent (typeMenu);
    addChildComponent (sidechain);
    sidechain.setSwitch (idOf ("detector"), (int) dsp::eq::DetectorSource::band, (int) dsp::eq::DetectorSource::external);
    sidechain.setReasonWhenDisabled ("Turn Reacts first, so that the band has something to follow");
    refresh();
}

juce::String EqBandCard::effectOf (BandType type, double hz, double gain, bool reacts)
{
    static constexpr std::array<std::array<const char*, 2>, 6> words
    {{
        { "Adds weight you can feel", "Takes out rumble" }, { "Makes it fuller", "Makes it leaner" }, { "Adds body", "Clears up mud" },
        { "Brings it to the front", "Moves it back" }, { "Brings words forward", "Softens what is harsh" }, { "Adds air and shine", "Makes it darker" }
    }};

    switch (type)
    {
        case BandType::lowCut:      return "Takes away what is below";
        case BandType::highCut:     return "Takes away what is above";
        case BandType::notch:       return "Takes out one narrow tone";
        case BandType::bandPass:    return "Leaves only this range";
        case BandType::allPass:     return "Moves the phase alone";
        case BandType::tilt:        return gain == 0.0 ? "Changes nothing yet" : gain > 0.0 ? "Leans toward the highs" : "Leans toward the lows";
        case BandType::bell: case BandType::lowShelf: case BandType::highShelf: break;
    }

    if (std::abs (gain) < 0.05) return reacts ? "Moves when it gets loud" : "Changes nothing yet";

    // A shelf is heard on its open side, not where its corner is.
    const int zone = EqGraph::zoneOf (type == BandType::lowShelf ? hz * 0.6 : type == BandType::highShelf ? hz * 1.6 : hz);
    return words[(std::size_t) zone][gain > 0.0 ? 0 : 1];
}

void EqBandCard::setPlace (int n, int of)
{
    if (n == number && of == count) return;
    number = n;
    count = of;
    repaint();
}

void EqBandCard::refresh()
{
    ControlGroup::refresh();

    const auto type = (BandType) device.choice (idOf ("type"));
    const bool isCut = type == BandType::lowCut || type == BandType::highCut;
    const float range = device.value (idOf ("dynamicRange"));
    const bool canReact = hasGain (type) && ! device.isOn ("phase"), reacts = canReact && range != 0.0f;
    setUsed (idOf ("gain"), hasGain (type));
    setUsed (idOf ("slope"), isCut);
    setUsed (idOf ("dynamicRange"), canReact);
    sidechain.setEnabled (reacts);
    setUsed (idOf ("threshold"), reacts && ! device.isOn (idOf ("autoThreshold")));
    for (auto* p : { "autoThreshold", "attack", "release", "detector" }) setUsed (idOf (p), reacts);

    if (const bool now = reacts && device.choice (idOf ("detector")) == (int) dsp::eq::DetectorSource::external; std::exchange (isExternal, now) != now) resized();
    if (sidechain.isVisible()) sidechain.refresh();
    if (typeMenu.isVisible()) typeMenu.refresh();

    const double hz = device.value (idOf ("freq"));
    const juce::String nowZone = EqGraph::zones()[(std::size_t) EqGraph::zoneOf (hz)].name;
    const auto nowEffect = effectOf (type, hz, device.value (idOf ("gain")), reacts);
    const juce::String nowReaction = device.isOn ("phase") ? "Bands can't react with linear phase"
                                   : ! hasGain (type) ? "This shape has no gain to move"
                                   : ! reacts ? "Reacts moves the gain when it is loud"
                                   : (range < 0.0f ? "Goes down by up to " : "Goes up by up to ") + juce::String (std::abs (range), 1) + " dB when it is loud";
    const bool nowOn = device.isOn (idOf ("on"));
    if (nowZone == zone && nowEffect == effect && nowReaction == reaction && nowOn == isOn) return;
    isOn = nowOn;
    zone = nowZone;
    effect = nowEffect;
    reaction = nowReaction;
    repaint();
}

void EqBandCard::wheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    auto& target = knob (idOf (e.mods.isAltDown() ? "dynamicRange" : "q")).face();
    if (target.isEnabled()) target.mouseWheelMove (e.getEventRelativeTo (&target), details);
}

void EqBandCard::show (const char* parameter, juce::Rectangle<int> area)
{
    auto& c = control (idOf (parameter));
    c.setBounds (area);
    c.setVisible (true);
}

void EqBandCard::showKnob (const char* parameter, int centerX, int nameLine, int width)
{
    constexpr auto knobSize = Knob::Size::medium;
    knob (idOf (parameter)).setFaceSize (knobSize);
    show (parameter, { centerX - width / 2, nameLine - ParameterKnob::nameLine (knobSize), width, ParameterKnob::heightFor (knobSize) });
}

void EqBandCard::resized()
{
    for (auto& c : all()) c->setVisible (false);
    typeMenu.setVisible (page == Page::docked);
    sidechain.setVisible (page == Page::docked || (page == Page::full && isExternal));
    sidechain.setWords ({}, page == Page::docked ? "This track" : "Choose a track");
    constexpr std::array main { "freq", "gain", "q", "dynamicRange" };

    if (page == Page::docked)
    {
        typeMenu.setBounds (8, 40, 104, 22);
        for (int i = 0; i < 4; ++i) showKnob (main[(std::size_t) i], 151 + i * 70, 53, 70);
        sidechain.setBounds (400, 36, 140, 22);
    }
    else if (page == Page::simple)
    {
        show ("type", { 156, 12, 227, 26 });
        show ("on", { 156, 46, 46, 22 });
        show ("solo", { 206, 46, 66, 22 });
        for (int i = 0; i < 4; ++i) showKnob (main[(std::size_t) i], 436 + i * 82, 56, 82);
    }
    else
    {
        show ("type", { 8, 32, 218, 26 });
        show ("slope", { 8, 64, 110, 22 });
        show ("on", { 122, 64, 40, 22 });
        show ("solo", { 166, 64, 60, 22 });
        show ("channel", { 8, 92, 218, 22 });
        show ("attack", { 8, 120, 107, ParameterSlider::height });
        show ("release", { 119, 120, 107, ParameterSlider::height });
        for (int i = 0; i < 4; ++i) showKnob (main[(std::size_t) i], 266 + i * 59, 83, 59);
        showKnob ("threshold", 502, 83, 59);
        show ("detector", { 240, 119, 128, 22 });
        sidechain.setBounds (374, 119, 96, 22);
        show ("autoThreshold", { 476, 119, 56, 22 });
    }

    refresh();
    repaint();
}

void EqBandCard::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);

    if (page == Page::full)
    {
        g.setColour (color::text3);
        drawText (g, reaction, TextStyle::small, { 240, 103, 292, 14 });
        return;
    }

    const juce::Point<int> badge { page == Page::docked ? 18 : 22, page == Page::docked ? 20 : 22 };
    drawDot (g, badge.toFloat(), 18.0f, isOn ? EqGraph::colorOf (band) : color::thumb);
    g.setColour (color::ink);
    drawText (g, juce::String (band + 1), TextStyle::smallStrong, juce::Rectangle<int> (24, 18).withCentre (badge), juce::Justification::centred);
    g.setColour (color::text);
    drawText (g, zone, page == Page::docked ? TextStyle::strong : TextStyle::title, { badge.x + 16, badge.y - 10, 104, 20 });
    if (page == Page::docked)
    {
        g.setColour (sidechain.isEnabled() ? color::text2 : color::textOff);
        return drawText (g, "Reacts to", TextStyle::small, sidechain.getBounds().translated (0, -20));
    }

    g.setColour (color::text2);
    drawText (g, effect, TextStyle::small, { 14, 35, 140, 14 });
    drawText (g, "Band " + juce::String (number) + " of " + juce::String (count), TextStyle::small, { 34, 54, 76, 14 }, juce::Justification::centred);
}
}
