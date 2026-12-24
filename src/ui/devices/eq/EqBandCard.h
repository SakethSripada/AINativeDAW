#pragma once

#include "EqGraph.h"
#include "EqShapes.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The settings of one band of an equalizer, below its graph, in the color of the band. The simple page says in words
    where the band is and what it does there. */
class EqBandCard final : public ControlGroup
{
public:
    EqBandCard (ShownDevice&, int band);

    const int band;

    void setPage (Page p)                               { page = p; resized(); }
    /** How many bands there are, and which of them this is. */
    void setPlace (int number, int of);
    void refresh() override;
    /** Over the graph the wheel turns the width of the band, and with Alt how far it reacts. */
    void wheel (const juce::MouseEvent&, const juce::MouseWheelDetails&);

    void paint (juce::Graphics&) override;
    void resized() override;

    /** What a band does to the sound, such as "Brings words forward". */
    static juce::String effectOf (dsp::eq::BandType, double hz, double gain, bool reacts);

private:
    Page page = Page::simple;
    int number = 0, count = 0;
    juce::String zone, effect, reaction;
    ParameterChoice typeMenu;                           // in the chain, where the pictures have no room
    SidechainChoice sidechain { device, {}, "Choose a track" };
    bool isExternal = false;

    juce::Colour knobColor() const override             { return EqGraph::colorOf (band); }
    std::string idOf (const char* parameter) const      { return EqGraph::idOf (band, parameter); }
    void show (const char* parameter, juce::Rectangle<int> area);
    void showKnob (const char* parameter, int centerX, int nameLine, int width);
    void placeSimple();
    void placeFull();
    void placeDocked();
};
}
