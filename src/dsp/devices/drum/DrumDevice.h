#pragma once

#include "DrumVoice.h"
#include "dsp/control/Smoother.h"
#include <atomic>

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
    double settleSeconds() const override                       { return 0; }
    double tailSeconds() const override                         { return tail.load (std::memory_order_relaxed); }

    /** Whether there is anything to render, for whoever plays several. */
    bool isSounding();

private:
    void updateMix();
    void updateTail();
    drum::Shape shapeFor (double softness) const;
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    void render (float* left, float* right, int numSamples);

    std::array<float, drum::numParameters> values;
    VoicePool<drum::DrumVoice, 2> voices;                       // one sounds, the rest are fading
    LinearSmoother gain, pan;
    double sampleRate = 48000;
    float bend = 0;
    std::uint64_t hits = 0;
    std::atomic<double> tail { 0 };
};
}
