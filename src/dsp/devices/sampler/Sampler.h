#pragma once

#include "SamplerParameters.h"
#include "dsp/core/Handoff.h"
#include "dsp/sample/SampleMap.h"
#include "dsp/synth/HeldNotes.h"
#include "dsp/synth/SampleVoice.h"

namespace daw::dsp
{
/** Plays samples across the keyboard: drum one-shots, 808s, loops and multisampled instruments. */
class SamplerDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    /** Message thread. Notes that are sounding finish on the samples they started with. */
    void setSamples (std::shared_ptr<const SampleMap> map)      { samples.publish (std::move (map)); }

    /** Message thread. Frees replaced samples that no note uses any more. */
    void releaseUnusedSamples()                                 { samples.collect(); }

    std::string_view id() const override                        { return "sampler"; }
    std::string_view name() const override                      { return "Sampler"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return sampler::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }

    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override               { return playhead.load (std::memory_order_relaxed); }

private:
    using Samples = Handoff<SampleMap>;

    struct Voice : SampleVoice
    {
        Samples::Ref samples;                           // keeps the zone alive
        const SampleZone* zone = nullptr;
        int chokeGroup = 0, key = 0;
    };

    template <typename Choice>
    Choice choice (sampler::Parameter p) const          { return (Choice) (int) std::lround (values[p]); }
    int fadeSamples() const                             { return (int) (values[sampler::chokeFade] * 0.001 * sampleRate); }

    void updateControls();
    SampleRegion regionFor (const SampleZone&, bool reverse) const;
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    void noteOff (std::int32_t noteId);
    void slide (const NoteEvent&);
    void startZone (const SampleZone&, const NoteEvent&, bool shouldGlide);
    bool stopIfToggled (int key);

    Samples samples;                                    // before the voices, which refer to it
    VoicePool<Voice, 64> voices;
    HeldNotes held;
    std::array<std::uint32_t, 128> presses {};          // of each key, for round robin

    std::array<float, sampler::numParameters> values;
    SampleVoice::Controls controls;
    double sampleRate = 48000;
    float bend = 0;
    double previousPitch = 60;
    bool hasPreviousPitch = false;
    bool controlsChanged = true, regionChanged = false;
    std::atomic<float> playhead { 0 };

    SamplerDevice();
};
}
