#pragma once

#include "dsp/spectral/SpectrumAnalyzer.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The spectrum that comes in and the one that goes out, and hanging from the top what is taken away
    just now. Lines mark where it works, and a point where it works harder. */
class ResonanceDisplay final : public DeviceDisplay
{
public:
    explicit ResonanceDisplay (ShownDevice& d) : DeviceDisplay (d)      { before.fill (floor); after.fill (floor); }
    ~ResonanceDisplay() override                            { connect (false); }

    void refresh() override;

private:
    static constexpr int numBins = dsp::SpectrumAnalyzer::numBins;
    static constexpr float floor = -90.0f, mostCut = 24.0f;
    using Levels = std::array<float, (std::size_t) numBins>;

    dsp::AudioTap* tap = nullptr;
    double analyzedRate = 0.0;
    std::array<dsp::SpectrumAnalyzer, 2> analyzers;         // of the sound as it came in, and as it went out
    std::vector<dsp::AudioTap::Frame> frames, single;
    Levels before {}, after {}, cuts {};

    void connect (bool shouldListen);
    bool read();
    bool readCuts();
    float cutY (float db) const                             { return juce::jmin (db, mostCut) / mostCut * ((float) getHeight() - 16.0f); }
    juce::Path lineOf (const Levels&) const;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class ResonanceView final : public DeviceView
{
public:
    explicit ResonanceView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 780; }
    void refresh() override;
    void resized() override;

private:
    ResonanceDisplay display { device };
    SidechainChoice sidechain { device };
};
}
