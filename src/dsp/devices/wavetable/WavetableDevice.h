#pragma once

#include "dsp/synth/SynthEngine.h"
#include "dsp/synth/TableSource.h"
#include <mutex>

namespace daw::dsp
{
namespace wavetable { struct SharedSources; struct SourceConfig; }

/** A polyphonic synthesizer on the shared engine, with two unison oscillators that play wavetables,
    warp and cross-modulation, a sub and noise. */
class WavetableDevice final : public polysynth::SynthEngine
{
public:
    /** Without a reader, tables can't come from files. */
    explicit WavetableDevice (TableAudio::Reader = nullptr);
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                                { return "wavetable"; }
    std::string_view name() const override                              { return "Synth"; }
    void prepare (const Setup&) override;

    /** The user's own table of an oscillator, from a file or a formula, or null while it plays a
        built-in one. For drawing and saving it, from any thread but the audio thread. */
    std::shared_ptr<const Wavetable> userTable (int oscillator) const;

private:
    std::unique_ptr<polysynth::VoiceSound> createSound() override;
    void refreshSound() override;
    DataResult prepareOwnData (int index, std::string_view) const override;
    void setOwnData (int index, std::shared_ptr<const PreparedData>) override;
    wavetable::SourceConfig oscillatorConfig (int index);

    const TableAudio::Reader readFile;
    bool isOffline = false;
    std::array<const Wavetable*, 2> builtIn {};                 // the chosen one of each oscillator, once it is made
    mutable std::mutex shownMutex;
    std::array<std::shared_ptr<const Wavetable>, 4> shown;      // in the order of the texts

    std::shared_ptr<wavetable::SharedSources> shared;
};
}
