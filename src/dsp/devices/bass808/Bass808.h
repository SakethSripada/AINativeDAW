#pragma once

#include "Bass808Parameters.h"
#include "BassVoice.h"
#include "dsp/synth/HeldNotes.h"
#include <atomic>

namespace daw::dsp
{
/** A synthesized 808 for bass lines. Plays one note at a time: overlapping notes and slides
    bend it, separate notes strike it again. The output is mono, so note pan is ignored. */
class Bass808Device final : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                        { return "bass808"; }
    std::string_view name() const override                      { return "808 Bass"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return bass808::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }
    double tailSeconds() const override                         { return tail.load (std::memory_order_relaxed); }

private:
    Bass808Device();

    void updateControls();
    void updateTail();
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    void noteOff (std::int32_t noteId);
    void glideTo (BassVoice&, double pitch, double seconds);

    template <typename Choice>
    Choice choice (bass808::Parameter p) const                  { return (Choice) (int) std::lround (values[p]); }
    double seconds (bass808::Parameter p) const                 { return values[p] * 0.001; }

    VoicePool<BassVoice, 4> voices;                             // one sounds, the rest are fading
    HeldNotes held;
    std::array<float, bass808::numParameters> values;
    BassVoice::Controls controls;
    double sampleRate = 48000;
    float bend = 0;
    double previousPitch = 60;
    std::atomic<double> tail { 0 };
    bool hasPreviousPitch = false, controlsChanged = true;
};
}
