#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SpectrumPath.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** The spectrum that goes out, over it what was there before, and hanging from the top what is taken away just now.
    Lines mark where it works, and a point where it works harder. */
class ResonancePicture final : public DeviceDisplay
{
public:
    explicit ResonancePicture (ShownDevice&);

    void refresh() override;
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    /** The most that is taken away anywhere, in dB. */
    float mostTaken() const                                 { return *std::max_element (cuts.begin(), cuts.end()); }

private:
    static constexpr int numBins = dsp::SpectrumAnalyzer::numBins;
    static constexpr float floor = -90.0f, mostCut = 36.0f;

    TapReader waves;
    double analyzedRate = 0.0;
    std::array<dsp::SpectrumAnalyzer, 2> analyzers;         // of the sound as it came in, and as it went out
    std::vector<dsp::AudioTap::Frame> single;
    SpectrumLevels before {}, after {}, cuts {};
    bool hasLabels = true;

    bool read();
    bool readCuts();
    float bottom() const                                    { return (float) getHeight() - 16.0f; }
    /** The first decibels get the most room. */
    float cutY (float db) const                             { return std::pow (juce::jlimit (0.0f, 1.0f, db / mostCut), 0.6f) * bottom() * 0.66f; }
    float focusY (float percent) const                      { return bottom() * (0.52f - 0.36f * percent * 0.01f); }
    float yOf (float db) const                              { return bottom() * juce::jlimit (0.0f, 1.0f, db / floor); }
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
