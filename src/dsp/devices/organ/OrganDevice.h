#pragma once

#include "dsp/devices/organ/OrganVoice.h"
#include "dsp/struck/Amplifier.h"
#include <atomic>
#include <vector>

namespace daw::dsp
{
/** An organ whose tones come from wheels that turn past pickups, mixed by drawbars. */
class OrganDevice final : public Processor
{
public:
    OrganDevice();

    std::string_view id() const override                        { return "organ"; }
    std::string_view name() const override                      { return "Organ"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return organ::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override { settings.set (index, value); }
    void process (Block&) override;
    int latencySamples() const override                         { return voices.latencySamples(); }
    double tailSeconds() const override                         { return 0.06; }

private:
    void tick();
    void finish (struck::Piece&, int samples);
    void addLeakage (struck::Piece&, int samples);
    void scan (struck::Piece&, int samples);

    struck::KeyedVoices<organ::OrganVoice, 48> voices;
    struck::FollowedSettings<organ::numParameters> settings;
    organ::Context context;
    struck::Amplifier amplifier;

    static constexpr std::size_t numLeaks = 96;         // the wheels, rounded up to groups of eight
    alignas (32) std::array<float, numLeaks> leaks {};  // how much of each wheel gets everywhere
    struck::Slope leakShare;
    double keysDown = 0;                                // follows whether any key is held

    // Vibrato: a line of coils and capacitors with a pickup that runs along it and back.
    std::vector<float> line;
    std::size_t linePosition = 0;
    double scannerPhase = 0;
    struck::Slope depth, moving, still;

    double sampleRate = 48000;
    bool isFirstTick = true;
};
}
