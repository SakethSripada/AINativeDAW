#pragma once

#include "dsp/synth/SynthEngine.h"

namespace daw::dsp
{
namespace fm { struct SharedState; }

/** A polyphonic synthesizer on the shared engine, with eight operators that modulate each other's phase
    in any way. */
class FmDevice final : public polysynth::SynthEngine
{
public:
    FmDevice();

    std::string_view id() const override                                { return "fm"; }
    std::string_view name() const override                              { return "FM Synth"; }
    void prepare (const Setup&) override;
    void setParameter (std::size_t index, float value) override;
    double tailSeconds() const override;
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

private:
    std::unique_ptr<polysynth::VoiceSound> createSound() override;
    void refreshSound() override;
    void updateTail() override;
    int voiceLimit() const override                                     { return affordable.load (std::memory_order_relaxed); }
    void updateVoiceLimit();

    std::shared_ptr<fm::SharedState> shared;
    std::atomic<float> operatorRelease { 0.1f };
    std::atomic<int> affordable { polysynth::maxVoices };
};
}
