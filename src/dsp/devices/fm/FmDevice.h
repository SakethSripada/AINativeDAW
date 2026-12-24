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

private:
    std::unique_ptr<polysynth::VoiceSound> createSound() override;
    void refreshSound() override;

    std::shared_ptr<fm::SharedState> shared;
    std::vector<float> settings;                                        // for the tail, which other threads ask for
    std::atomic<float> operatorRelease { 0.1f };
};
}
