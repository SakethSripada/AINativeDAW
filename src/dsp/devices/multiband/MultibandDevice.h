#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/multiband/MultibandParameters.h"
#include "dsp/dynamics/DynamicsCore.h"
#include "dsp/filter/Crossover.h"

namespace daw::dsp
{
/** Up to six bands that are each turned down when loud, and lifted or lowered when quiet. */
class MultibandDevice final : public Processor
{
public:
    MultibandDevice();

    std::string_view id() const override                        { return "multiband"; }
    std::string_view name() const override                      { return "Multiband"; }
    std::span<const ParameterInfo> parameters() const override  { return multiband::parameterTable(); }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override;
    bool hasSidechain() const override                          { return true; }
    std::span<const MeterInfo> meters() const override          { return multiband::meterTable(); }
    float meterValue (std::size_t) const override;

private:
    using Ramp = EffectFrame::Ramp;
    static constexpr int maxChunk = EffectFrame::maxChunk;
    static_assert (maxChunk <= DynamicsCore::maxChunk);

    struct Band
    {
        DynamicsCore dynamics;
        LinearSmoother gain, audible;
        PeakMeter level;
        std::atomic<float> gainChange { 0 };
    };

    float value (multiband::Global p) const                     { return values[multiband::indexOf (p)]; }
    float value (int band, multiband::PerBand p) const          { return values[multiband::indexOf (band, p)]; }

    void applyGlobals();
    void applyBand (int);
    void applyAudible();
    void processChunk (EffectFrame::Chunk&);
    void addBand (int, EffectFrame::Chunk&, const float* const* own, const float* const* key,
                  const Ramp& drives, const Ramp& wet);

    std::array<float, multiband::numParameters> values {};
    double sampleRate = 48000;
    int numBands = 3;

    EffectFrame frame;
    Crossover crossover, keyCrossover;                          // of the sound and of the sidechain
    bool wasKeyed = false;
    LinearSmoother input, mix;
    std::array<Band, multiband::maxBands> bands;
};
}
