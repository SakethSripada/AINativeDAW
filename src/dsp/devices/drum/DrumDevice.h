#pragma once

#include "DrumVoice.h"
#include "dsp/control/Smoother.h"

namespace daw::dsp
{
/** A drum machine for one drum. A new hit cuts off the one before, as on a real drum.
    Changes to the sound take effect with the next hit; level and pan move at once. */
class DrumDevice final : public Processor
{
public:
    DrumDevice();

    std::string_view id() const override                        { return "drum"; }
    std::string_view name() const override                      { return "Drum Synth"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return drum::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;

private:
    void updateMix();
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    void render (float* left, float* right, int numSamples);

    std::array<float, drum::numParameters> values;
    VoicePool<drum::DrumVoice, 2> voices;                       // one sounds, the rest are fading
    LinearSmoother gain, pan;
    double sampleRate = 48000;
    float bend = 0;
    std::uint64_t hits = 0;
};
}
