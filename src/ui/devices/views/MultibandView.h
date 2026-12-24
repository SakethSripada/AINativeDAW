#pragma once

#include "dsp/devices/multiband/MultibandParameters.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The bands side by side: their level, both thresholds and how much each is turned up or down.
    Drag the lines between them, or the thresholds of the chosen band. */
class MultibandGraph final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    std::function<void()> onBandChosen;

    int currentBand() const                             { return juce::jmin (current, numBands() - 1); }
    static std::string idOf (int band, std::string_view parameter);
    static juce::Colour colourOf (int band);

    void refresh() override;

private:
    static constexpr float quietest = -80.0f;

    int current = 1;
    std::array<float, dsp::multiband::maxBands> levels = silent(), changes {};
    std::array<float, dsp::multiband::maxBands - 1> splits {};

    static std::array<float, dsp::multiband::maxBands> silent()     { std::array<float, dsp::multiband::maxBands> l; l.fill (quietest); return l; }
    int numBands() const                                { return device.choice ("bands") + 1; }
    FrequencyAxis axis() const                          { return { (float) getWidth() }; }
    float yOf (float db) const                          { return juce::jlimit (0.0f, 1.0f, db / quietest) * (float) getHeight(); }
    juce::Range<float> columnOf (int band) const;

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void press (const juce::MouseEvent&) override;
    void draw (juce::Graphics&) override;
};

/** The settings of one band. */
class MultibandPanel final : public ControlGroup
{
public:
    static constexpr int width = 260;

    MultibandPanel (ShownDevice&, int band);

    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const int band;
    juce::Colour knobColour() const override            { return MultibandGraph::colourOf (band); }
    std::string idOf (std::string_view parameter) const { return MultibandGraph::idOf (band, parameter); }
};

class MultibandView final : public DeviceView
{
public:
    explicit MultibandView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                     { return 860; }
    void refresh() override;
    void resized() override;

private:
    MultibandGraph graph { device };
    std::unique_ptr<MultibandPanel> panel;
    int shownBand = -1;
    juce::Rectangle<int> panelArea;
    SidechainChoice sidechain { device };

    void showPanel();
};
}
