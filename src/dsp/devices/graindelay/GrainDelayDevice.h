#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/grain/GrainCloud.h"

namespace daw::dsp
{
/** Echoes made of short grains, each with a time, pitch and direction of its own. Freeze stops the
    recording that they are cut from, and the grains go on around one moment for as long as it is on. */
class GrainDelayDevice final : public Processor
{
public:
    enum Parameter : std::size_t
    {
        sync, time, note, feedback, freeze,
        grainSize, grainRate, scatter, pitch, pitchSpread, backward, spread, shape,
        lowCut, highCut, mix, output, bypass, numParameters
    };

    static constexpr int maxGrains = 64;
    static constexpr double longestDelay = 4;                       // seconds

    GrainDelayDevice();
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                            { return "graindelay"; }
    std::string_view name() const override                          { return "Grain Delay"; }
    std::span<const ParameterInfo> parameters() const override;
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override;

    /** The delay in seconds for a tempo. For drawing it as well. */
    static double delayFor (bool isSynced, double milliseconds, int note, double beatsPerMinute);

private:
    static constexpr int loopDelay = EffectFrame::maxChunk;         // what comes back is this much late, whatever the block size

    void processChunk (EffectFrame::Chunk&);

    std::array<float, numParameters> values {};
    double sampleRate = 48000, tempo = 120;
    LiveRecording recording;
    GrainCloud<LiveRecording> grains;
    BandLimiter filter;
    std::array<Svf, 2> lows;                                        // that all grains have in common
    Svf::Coefficients lowCorrection;
    LinearSmoother lowGain, lowCorner;                              // that is made for
    bool isCorrectionNew = true;                                    // so that it doesn't glide from nothing
    LinearSmoother recordGain;                                      // no hard cut where a frozen recording goes on
    DcBlocker<double> dcBlockers[2];
    LinearSmoother feedbackGain;
    std::array<std::array<float, loopDelay>, 2> loop {};
    int loopPosition = 0;
    EffectFrame frame;
};
}
