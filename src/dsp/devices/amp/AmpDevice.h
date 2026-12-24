#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/amp/AmpCore.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/impulse/KernelBuilder.h"

namespace daw::dsp
{
/** A guitar or bass amplifier with a speaker cabinet in front of a microphone. The cabinets are made in
    code and played by convolution. A cabinet file of the user's own can take their place. */
class AmpDevice final : public Processor, public HasWaves
{
public:
    /** Without a reader, cabinets can't come from files. */
    explicit AmpDevice (ImpulseAudio::Reader = nullptr);
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                            { return "amp"; }
    std::string_view name() const override                          { return "Amplifier"; }
    std::span<const ParameterInfo> parameters() const override      { return amp::table; }
    std::span<const DataInfo> data() const override;
    DataResult prepareData (std::size_t, std::string_view) const override;
    void setData (std::size_t, std::shared_ptr<const PreparedData>) override;

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return core.latencySamples(); }
    double tailSeconds() const override                             { return 0.5 + builder.length(); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                    { return frame.waveTap(); }

private:
    void processChunk (const EffectFrame::Chunk&);
    void closeGate (const EffectFrame::Chunk&);
    void wantCabinet();

    const ImpulseAudio::Reader readFile;
    amp::Values values {};
    double sampleRate = 48000;
    bool isOffline = false;
    int untilLook = 0;                                              // offline: samples before the cabinet may change again
    amp::AmpCore core;
    StagedConvolver convolver;
    KernelBuilder builder;
    std::array<DcBlocker<double>, 2> blockers;

    float heard = 0, heardFall = 0, open = 1, opening = 0, closing = 0;
    int held = 0, holding = 0;                                      // samples before it closes
    bool isGateOpen = true;
    LinearSmoother gateShare;
    EffectFrame frame;
};
}
