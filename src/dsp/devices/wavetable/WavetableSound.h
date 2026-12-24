#pragma once

#include "dsp/core/Handoff.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/devices/wavetable/SoundSource.h"
#include "dsp/synth/SynthVoice.h"
#include "dsp/synth/UnisonOscillator.h"

namespace daw::dsp::wavetable
{
enum SourceIndex : std::size_t { oscillator1, oscillator2, oscillator3, subOscillator, noise, numSources };
enum SoundIndex : std::size_t { sampleSound, grainSound, numSounds };

/** The parts of a sound source that can't be ramped, and where it goes. */
struct SourceConfig
{
    UnisonOscillator::Config oscillator;
    bool isOn = false;
    std::array<bool, numBuses> toBus {};
    ModMode modMode = ModMode::off;
    SourceIndex modulator = oscillator2;

    bool operator== (const SourceConfig&) const = default;
};

using UserTable = Handoff<Wavetable>;

/** What the voices share. The synth writes it before each control tick. */
struct SharedSources
{
    std::array<UserTable, numOscillators * tableText::numPerOscillator> incoming;    // before what refers to it
    std::array<UserTable::Ref, numOscillators> userTables;                      // those the configurations point to
    std::array<SourceConfig, numSources> sources;

    std::array<UserSound, numSounds> incomingSounds;
    std::array<UserSound::Ref, numSounds> userSounds;
    std::array<SoundConfig, numSounds> sounds;
    OscillatorKernel kernel = nullptr;
};

/** The raw sound of a voice: three oscillators, a sub and noise, which can modulate each
    other, and a sample and grains. */
class WavetableSound final : public VoiceSound
{
public:
    /** Allocates. */
    explicit WavetableSound (std::shared_ptr<const SharedSources>);

    void start (const VoiceContext&, Random&) override;
    void retrigger() override                                       { isRestarted = true; }
    void setTarget (const VoiceContext&, const Target&) override;
    void render (const VoiceContext&, VoiceBuffers&, int samples) override;
    void finishPiece (int samples) override;
    void stop() override;

private:
    struct Part
    {
        UnisonOscillator oscillator;
        SourceConfig config;
        UserTable::Ref userTable;               // keeps the table alive while it is heard
        double swing = 0;                       // phase gathered by frequency modulation, in cycles
    };

    /** A sound source, and the one it replaces while a change to its configuration crossfades. */
    struct Source
    {
        Part current, previous;
        int fadeRemaining = 0;
    };

    using Modulators = std::array<StereoPiece, numSources>;
    void renderModulators (const VoiceContext&, Modulators&, int voiceSamples) const;
    void renderPart (std::size_t source, Part&, const Modulators&, VoiceBuffers&, int voiceSamples);
    void findModulators();
    bool isNeeded (std::size_t source, const Part& part) const      { return part.config.isOn || isModulating[source]; }
    void setSoundTargets (const VoiceContext&, const Target&);
    UnisonOscillator::Target targetOf (const VoiceContext&, std::size_t source, const Target&);

    const std::shared_ptr<const SharedSources> owner;       // outlives the parts below, which refer to its tables
    const SharedSources& shared;

    std::array<Source, numSources> sources;
    std::array<bool, numSources> isModulating {};           // others, so its phase is needed even if it is off
    std::array<Ramp, numOscillators> modulationDepth;
    std::array<LevelGain, numSources> gains;

    SampleOscillator sample;
    GrainOscillator grains;
    std::array<LevelGain, numSounds> soundGains;
    std::uint64_t grainSeed = 1;
    bool isRestarted = false;                                   // since the last target
    bool wasSampleHeard = false, wereGrainsHeard = false;       // else their ramps have nothing to go on from
};
}
