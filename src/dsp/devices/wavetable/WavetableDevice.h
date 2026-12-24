#pragma once

#include "dsp/sample/SampleBuffer.h"
#include "dsp/synth/SynthEngine.h"
#include "dsp/synth/TableSource.h"
#include <mutex>

namespace daw::dsp
{
namespace wavetable { struct SharedSources; struct SourceConfig; }

/** A polyphonic synthesizer on the shared engine, with three unison oscillators that play wavetables,
    warp and cross-modulation, a sub, noise, and two sources that play recorded sounds: a sample and grains. */
class WavetableDevice final : public polysynth::SynthEngine
{
public:
    /** Reads a sound, or says why it can't. */
    using SoundReader = std::shared_ptr<const SampleBuffer> (*) (const std::string& path, std::string& error);

    /** Without readers, tables and sounds can't come from files. */
    explicit WavetableDevice (TableAudio::Reader = nullptr, SoundReader = nullptr);
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                                { return "wavetable"; }
    std::string_view name() const override                              { return "Synth"; }
    void prepare (const Setup&) override;

    /** The user's own table of an oscillator, from a file or a formula, or null while it plays a
        built-in one. For drawing and saving it, from any thread but the audio thread. */
    std::shared_ptr<const Wavetable> userTable (int oscillator) const;

    /** The same for the sound of the sample, 0, and of the grains, 1. */
    std::shared_ptr<const SampleBuffer> userSound (int source) const;

private:
    std::unique_ptr<polysynth::VoiceSound> createSound() override;
    void refreshSound() override;
    DataResult prepareOwnData (int index, std::string_view) const override;
    void setOwnData (int index, std::shared_ptr<const PreparedData>) override;
    wavetable::SourceConfig oscillatorConfig (int index);
    void refreshRecordedSounds();

    const TableAudio::Reader readFile;
    const SoundReader readSound;
    bool isOffline = false;
    std::array<const Wavetable*, 3> builtIn {};                 // the chosen one of each oscillator, once it is made
    mutable std::mutex shownMutex;
    std::array<const SampleBuffer*, 2> builtInSounds {};
    std::array<std::shared_ptr<const Wavetable>, 6> shown;      // in the order of the texts
    std::array<std::shared_ptr<const SampleBuffer>, 2> shownSounds;

    std::shared_ptr<wavetable::SharedSources> shared;
};
}
