#pragma once

#include "dsp/devices/multiband/MultibandParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SpectrumPath.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** The bands side by side over the spectrum that goes out: their level, both thresholds and how much each is turned
    up or down. The lines between them and the thresholds of the chosen band are dragged. */
class MultibandGraph final : public DeviceDisplay
{
public:
    explicit MultibandGraph (ShownDevice&);

    std::function<void()> onBandChosen;

    int currentBand() const                             { return juce::jmin (current, numBands() - 1); }
    int numBands() const                                { return device.choice ("bands") + 1; }
    static std::string idOf (int band, std::string_view parameter);
    static juce::Colour colorOf (int band);

    void refresh() override;

private:
    static constexpr float quietest = -80.0f;
    using PerBand = std::array<float, dsp::multiband::maxBands>;

    TapReader waves;
    dsp::SpectrumAnalyzer analyzer;
    std::vector<dsp::AudioTap::Frame> output;
    double analyzedRate = 0.0;
    SpectrumLevels spectrum;

    int current = 1;
    PerBand levels, changes {};
    std::array<float, dsp::multiband::maxBands - 1> splits {};

    FrequencyAxis axis() const                          { return { (float) getWidth() }; }
    float yOf (float db) const                          { return juce::jlimit (0.0f, 1.0f, db / quietest) * (float) getHeight(); }
    juce::Range<float> columnOf (int band) const;
    bool isLow (int band) const                         { return value (idOf (band, "lowRatio")) > 1.0f; }

    bool readSpectrum();
    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void press (const juce::MouseEvent&) override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
