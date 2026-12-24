#pragma once

#include "EqGraph.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"

namespace daw::ui
{
/** The settings of one band of an equalizer. */
class EqBandPanel final : public ControlGroup
{
public:
    static constexpr int width = 190;

    EqBandPanel (ShownDevice&, int band);

    void refresh() override;
    void wheel (const juce::MouseEvent&, const juce::MouseWheelDetails&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const int band;
    juce::Colour knobColor() const override             { return EqGraph::colorOf (band); }
    std::string idOf (const char* parameter) const      { return EqGraph::idOf (band, parameter); }
};

class EqView final : public DeviceView
{
public:
    explicit EqView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                     { return 844; }
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

    EqGraph& curve()                                    { return graph; }

private:
    EqGraph graph { device };
    std::unique_ptr<EqBandPanel> panel;
    juce::Rectangle<int> panelArea;
    Dropdown rangeChoice { "Range of the graph" }, compare { "Spectrum of another track" };
    std::vector<int> comparable;            // devices that can be compared with, as listed

    void showPanel();
    void updateComparable();
};
}
