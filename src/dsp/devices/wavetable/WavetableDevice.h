#pragma once

#include "dsp/synth/SynthEngine.h"

namespace daw::dsp
{
class Wavetable;
namespace wavetable { struct SharedSources; struct SourceConfig; }

/** A polyphonic synthesizer on the shared engine, with two unison oscillators that play wavetables,
    warp and cross-modulation, a sub and noise. */
class WavetableDevice final : public polysynth::SynthEngine
{
public:
    WavetableDevice();
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                                { return "wavetable"; }
    std::string_view name() const override                              { return "Wavetable"; }
    void prepare (const Setup&) override;

    /** Plays a table of the user's instead of the chosen built-in one. Null goes back. Safe while
        audio runs, from one thread at a time other than the audio thread. */
    void setUserTable (int oscillator, std::shared_ptr<const Wavetable>);

private:
    std::unique_ptr<polysynth::VoiceSound> createSound() override;
    void refreshSound() override;
    wavetable::SourceConfig oscillatorConfig (int index) const;

    std::shared_ptr<wavetable::SharedSources> shared;
};
}
