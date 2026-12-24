#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/deesser/DeesserParameters.h"
#include "dsp/filter/StereoSection.h"
#include "dsp/spectral/SpectralGain.h"
#include <array>
#include <atomic>
#include <cmath>

namespace daw::dsp
{
/** Turns down S sounds. It reacts to the share of highs in the sound instead of their level, and
    works with filters that are flat until then, so nothing changes between two S sounds. */
class DeesserDevice final : public Processor, public HasWaves
{
public:
    enum Meter { gainReductionMeter, inputMeter, outputMeter, shareMeter };

    DeesserDevice();

    std::string_view id() const override                        { return "deesser"; }
    std::string_view name() const override                      { return "De-esser"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                { return frame.waveTap(); }

    /** For drawing Spectral: how many dB are taken away just now at each of some frequencies, from 1 to 20 kHz with
        the same step between them. Any thread. */
    static constexpr std::size_t numTones = 96;
    static double toneHz (std::size_t index)                    { return 1000.0 * std::pow (20.0, (double) index / (double) (numTones - 1)); }
    float toneCut (std::size_t index) const                     { return shownTones[index].load (std::memory_order_relaxed); }

private:
    using Parameters = DeesserParameters;
    using Ramp = EffectFrame::Ramp;
    static constexpr int maxChunk = EffectFrame::maxChunk;
    static constexpr int updateInterval = 4;                    // samples; the filters glide in between

    /** Follows a level quickly up and gently down. */
    struct Follower
    {
        double value = 0;
        double next (double x, double up, double down)          { return value += (x > value ? up : down) * (x - value); }
    };

    /** Moves in a straight line from one set of coefficients to the next. It starts flat. */
    class GlidingFilter
    {
    public:
        void moveTo (const StereoSection::Coefficients& c)      { from = to; to = c; difference = to + from.scaled (-1.0); }
        bool isShaping() const                                  { return to.direct != 1.0 || from.direct != 1.0; }
        Double2 process (Double2 x, double along)               { return section.process (x, from + difference.scaled (along)); }

    private:
        StereoSection section;
        StereoSection::Coefficients from, to, difference { 0, 0, 0, 0, 0, 0 };
    };

    void applyParameters();
    void processChunk (EffectFrame::Chunk&);
    const float* const* findTones (EffectFrame::Chunk&);
    double findReduction (double highs, double all);
    void updateFilters (double reductionDb);

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    int latency = 0;

    EffectFrame frame;
    SidechainFilter highBand;
    Follower highPower, allPower, reductionDb;
    double powerAttack = 1, powerRelease = 1, attack = 1, release = 1;
    LinearSmoother threshold, range, listen;
    std::array<LinearSmoother, 4> modeShares;                   // of the reduction, so that modes blend into each other
    FrequencySmoother lowHz, highHz;
    double shelfG = 0, bandG = 0, bandK = 0;                    // 0 until they are worked out
    GlidingFilter shelf, band;
    bool usesShelf = false, usesBand = false;
    double wholeGain = 1, nextWholeGain = 1;

    // For Spectral: the sound without its whistling tones, and how much of that is let through.
    SpectralGain tones;
    Ramp smoothed[2];
    const float* smoothedChannels[2] { smoothed[0].data(), smoothed[1].data() };
    bool usesTones = false, haveTonesChanged = true;
    int sinceTonesChanged = 0;
    double toneShare = 0, nextToneShare = 0;

    int phase = 0;                                              // of updateInterval
    PeakMeter reduction;
    std::atomic<float> shownShare { -60 };
    static constexpr int showTonesEvery = 512;                  // samples
    int untilTonesShown = 0;
    std::array<std::atomic<float>, numTones> shownTones {};
};
}
