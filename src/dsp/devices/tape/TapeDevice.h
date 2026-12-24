#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/tape/Magnetics.h"
#include "dsp/devices/tape/Transport.h"
#include "dsp/devices/tape/WearNoise.h"
#include "dsp/filter/BandLimiter.h"

namespace daw::dsp
{
/** Tape machines, cassettes and records: how they color sound, waver, wear out and make noise.

        record and play back -> motor and damage -> noises -> cuts -> mix */
class TapeDevice final : public Processor, public HasWaves
{
public:
    static std::unique_ptr<Processor> create();
    TapeDevice();

    std::string_view id() const override                            { return "tape"; }
    std::string_view name() const override                          { return "Tape"; }
    std::span<const ParameterInfo> parameters() const override      { return tape::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return magnetics.latencySamples() + transport.latencySamples(); }
    double tailSeconds() const override;
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

    AudioTap& waveTap() override                                    { return frame.waveTap(); }

    /** For drawing: every motionStep samples how far the pitch is off, in cents, as left, and how much
        contact the head has, 0 to 1, as right. */
    AudioTap& motionTap()                                           { return motion; }
    static constexpr int motionStep = 256;

private:
    void processChunk (const EffectFrame::Chunk&);

    tape::Values values {};
    tape::Magnetics magnetics;
    tape::Transport transport;
    tape::WearNoise noise;
    BandLimiter cuts;
    EffectFrame frame;
    AudioTap motion;
    int untilMotion = 0;
};
}
