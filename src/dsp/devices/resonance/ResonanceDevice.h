#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/spectral/SpectralGain.h"
#include "dsp/spectral/SpectrumAnalyzer.h"

namespace daw::dsp
{
struct ResonanceParameters
{
    enum Index { depth, tolerance, maxCut, detail, attack, release, lowEdge, highEdge, focusFrequency, focus, removed, mix, output, bypass, count };

    static constexpr std::string_view details[] { "Broad", "Medium", "Fine" };
    static constexpr double bandwidths[] { 1.0 / 4, 1.0 / 12, 1.0 / 24 };           // octaves
    static constexpr float lowOff = 20, highOff = 20000;

    static const std::array<ParameterInfo, count> table;

    /** How much of the reduction a frequency gets, from 0 up to 2, for values in the order of the table. */
    static float weightAt (std::span<const float> values, double hz);
};

/** Turns down single notes, rings and harsh peaks that stick out of a sound for as long as they do. It
    compares each narrow band with the octave around it, so it works the same at any level. */
class ResonanceDevice final : public Processor, public HasWaves
{
public:
    static std::unique_ptr<Processor> create();
    ResonanceDevice();

    std::string_view id() const override                            { return "resonance"; }
    std::string_view name() const override                          { return "Resonance Suppressor"; }
    std::span<const ParameterInfo> parameters() const override      { return Parameters::table; }
    bool hasSidechain() const override                              { return true; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override                             { return 0.25; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                    { return frame.waveTap(); }

    /** For drawing: how many dB are taken away just now in each band of SpectrumAnalyzer. Any thread. */
    float reduction (int band) const                                { return shown[(std::size_t) band].load (std::memory_order_relaxed); }

private:
    using Parameters = ResonanceParameters;

    void applySettings();
    void mixDown();
    void processChunk (const EffectFrame::Chunk&);

    static constexpr int showEvery = 1024, applyEvery = 1024;       // samples

    std::array<float, Parameters::count> values {};
    bool haveSettingsChanged = true, haveWeightsChanged = true;
    int sinceApplied = 0;                                           // samples
    SpectralGain gain;
    LinearSmoother listen;
    EffectFrame frame;
    int untilShown = 0;
    std::array<std::atomic<float>, SpectrumAnalyzer::numBins> shown {};
    std::atomic<float> most { 0 };
};
}
