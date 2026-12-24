#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/character/GainCell.h"
#include "dsp/dynamics/SidechainFilter.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/resample/Oversampler.h"

namespace daw::dsp
{
/** A compressor with the behavior of four kinds of circuit: how each turns down and lets go, and the
    harmonics it adds. It has few settings, and they mean what they do in the chosen model. */
class CharacterDevice final : public Processor, public HasWaves
{
public:
    static std::unique_ptr<Processor> create();
    CharacterDevice();

    std::string_view id() const override                            { return "character"; }
    std::string_view name() const override                          { return "Character Compressor"; }
    std::span<const ParameterInfo> parameters() const override      { return Parameters::table; }
    bool hasSidechain() const override                              { return true; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return oversampler.latencySamples(); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                    { return frame.waveTap(); }

    /** The settings of the gain cell for values in the order of the table, also for drawing. */
    static GainCell::Settings cellSettings (std::span<const float> values);

private:
    using Parameters = CharacterParameters;
    using Ramp = EffectFrame::Ramp;

    void applySettings();
    void processChunk (const EffectFrame::Chunk&);
    void colorIn (float* const* audio, const Ramp* reductionsDb, int numSamples);

    static constexpr int factor = 4;

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    std::array<GainCell, 2> cells;
    GainCell usual;                                                 // hears a sound of the usual level, for automatic makeup
    std::array<float, 2> peaks {};
    float peakFall = 0;
    SidechainFilter filter;
    LinearSmoother threshold, link, makeup, automatic, color, roughness, driveBase, uneven;
    Oversampler oversampler;
    SoftSaturator saturator;
    Double2 lastClean;
    std::array<DcBlocker<double>, 2> blockers;
    PeakMeter reduction;
    EffectFrame frame;
};
}
