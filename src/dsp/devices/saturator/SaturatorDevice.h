#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/Meter.h"
#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/saturator/SaturatorEngine.h"

namespace daw::dsp
{
/** A saturator and clipper with a choice of curves. */
class SaturatorDevice final : public Processor, public HasWaves
{
public:
    static std::unique_ptr<Processor> create();
    SaturatorDevice();

    std::string_view id() const override                        { return "saturator"; }
    std::string_view name() const override                      { return "Saturator"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }
    int latencySamples() const override                         { return engines[0].latencySamples(); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    /** The sound that came in on the left and the one that goes out on the right, both in mono. The first is
        as early as it came, before the latency of the oversampling. */
    AudioTap& waveTap() override                                { return waves; }

private:
    using Parameters = SaturatorParameters;
    static constexpr int maxChunk = SaturatorEngine::maxChunk;

    SaturatorEngine::Configuration wantedConfiguration() const;
    void applyParameters();
    void processChunk (float* left, float* right, int numSamples);
    void finishChunk (float* left, float* right, int numSamples);

    SaturatorEngine::Values values {};
    double sampleRate = 48000;
    int preparedQuality = 2;

    std::array<SaturatorEngine, 2> engines;
    std::size_t active = 0;
    int warmUpLength = 0, fadeLength = 1;
    int changePosition = -1;                // samples since the other engine started, or -1

    LinearSmoother output, ceiling;
    Bypass bypass;
    PeakMeter inputLevel, outputLevel;
    AudioTap waves;
};
}
