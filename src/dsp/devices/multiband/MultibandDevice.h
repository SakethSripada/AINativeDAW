#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/multiband/MultibandParameters.h"
#include "dsp/dynamics/DynamicsCore.h"
#include "dsp/filter/Crossover.h"
#include "dsp/filter/LinearCrossover.h"

namespace daw::dsp
{
/** Up to six bands that are each turned down when loud, and lifted or lowered when quiet. */
class MultibandDevice final : public Processor, public HasWaves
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
    int latencySamples() const override                         { return latency; }
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                { return frame.waveTap(); }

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
    void processBand (int, EffectFrame::Chunk&, const float* const* own, const float* const* key,
                      const Ramp& drives, const Ramp& wet);
    void equalize (EffectFrame::Chunk&);

    std::array<float, multiband::numParameters> values {};
    double sampleRate = 48000;
    int numBands = 3, latency = 0;
    multiband::Kind kind = multiband::Kind::filters;

    EffectFrame frame;
    Crossover crossover, keyCrossover;                          // of the sound and of the sidechain
    LinearCrossover linear, linearKey;                          // take their place for linear phase
    bool wasKeyed = false;

    /** For the dynamic equalizer: a shelf at each split, up or down by the difference between its neighbors. */
    struct Shelf
    {
        StereoSection section;
        StereoSection::Coefficients from, to;
    };

    static constexpr int shelfInterval = 8;                     // samples; the shelves glide in between
    std::array<std::array<Shelf, multiband::maxBands - 1>, 2> shelves;
    std::array<double, 2> lowestGain { 1, 1 }, nextLowestGain { 1, 1 };
    std::array<std::array<float, multiband::maxBands>, 2> shelfGains {};
    bool isFirstShelf = true;
    std::array<std::array<Ramp, 2>, multiband::maxBands> bandGains;
    std::array<FrequencySmoother, multiband::maxBands - 1> corners;
    int shelfPhase = 0;
    LinearSmoother input, mix;
    std::array<Band, multiband::maxBands> bands;
};
}
