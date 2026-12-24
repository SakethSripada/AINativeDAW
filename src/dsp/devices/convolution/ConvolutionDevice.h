#pragma once

#include "dsp/control/RandomLfo.h"
#include "dsp/delay/DelayTime.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/convolution/ConvolutionParameters.h"
#include "dsp/impulse/KernelBuilder.h"
#include "dsp/dynamics/Ducker.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/Shelf.h"

namespace daw::dsp
{
/** A reverb that plays every sound through the response of a real or imagined space.

        predelay -> cuts -> convolution -> shelves -> drift -> width -> duck -> mix

    There is no latency. What changes the response itself is worked out on another thread and fades in. */
class ConvolutionDevice final : public Processor
{
public:
    /** Without a reader, responses can't come from files. */
    explicit ConvolutionDevice (ImpulseAudio::Reader = nullptr);
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                            { return "convolution"; }
    std::string_view name() const override                          { return "Convolution Reverb"; }
    std::span<const ParameterInfo> parameters() const override      { return Parameters::table; }
    std::span<const DataInfo> data() const override;
    DataResult prepareData (std::size_t, std::string_view) const override;
    void setData (std::size_t, std::shared_ptr<const PreparedData>) override;

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override;
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t index) const override             { return index == 0 ? frame.inputDb() : frame.outputDb(); }

    /** What is heard for a click, for drawing it. Any thread but the audio thread. Null before the first is ready. */
    std::shared_ptr<const ImpulseOutline> outline() const           { return builder.outline(); }

private:
    using Parameters = ConvolutionParameters;
    using Ramp = EffectFrame::Ramp;

    /** Two reads that drift apart, so that the tail is never quite the same. */
    struct Drift
    {
        std::array<SincDelayLine, 2> lines;
        std::array<RandomLfo, 2> wander;
        LinearSmoother amount, depth;
        float cycles = 0;
        int untilNext = 0;
        std::array<float, 2> target {}, now {}, step {};
    };

    bool isOn (Parameters::Index p) const                           { return values[p] >= 0.5f; }
    double predelaySamples (double beatsPerMinute) const;
    void wantKernel();
    void updateShelves (float lowGainDb, float highGainDb);
    void processChunk (const EffectFrame::Chunk&);
    void delayAndCut (float* left, float* right, int numSamples);
    void convolve (float* left, float* right, int numSamples);
    void drift (float* left, float* right, int numSamples);

    static constexpr int driftStep = 16;

    std::array<float, Parameters::count> values {};
    const ImpulseAudio::Reader readFile;
    double sampleRate = 48000, lastTempo = 120;
    bool isOffline = false, jumpToPredelay = true;
    int untilLook = 0;                                              // offline: samples before the response may change again

    std::array<SincDelayLine, 2> predelayLines;
    DelayTime predelayTime;
    BandLimiter cuts;
    StagedConvolver convolver;
    KernelBuilder builder;
    std::array<Shelf, 2> lowShelves, highShelves;
    Shelf::Settings lowShelf, highShelf;
    LinearSmoother lowDb, highDb, width;
    Drift drifting;
    Ducker ducker;
    EffectFrame frame;
};
}
