#pragma once

#include "SlicerParameters.h"
#include "dsp/core/Handoff.h"
#include "dsp/sample/Slices.h"
#include "dsp/synth/SampleVoice.h"

namespace daw::dsp
{
/** Cuts a recording into slices and puts each on its own key. */
class SlicerDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    /** Message thread. Notes that are sounding finish on the audio they started with. */
    void setSource (std::shared_ptr<const SliceSource> source)  { sources.publish (std::move (source)); }

    /** Message thread. Frees replaced audio that no note uses any more. */
    void releaseUnusedSources()                                 { sources.collect(); }

    std::string_view id() const override                        { return "slicer"; }
    std::string_view name() const override                      { return "Slicer"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return slicer::parameterTable; }
    std::span<const DataInfo> data() const override             { return slicer::dataTable; }
    DataResult prepareData (std::size_t, std::string_view) const override;
    void setData (std::size_t, std::shared_ptr<const PreparedData>) override;
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }

    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override               { return playhead.load (std::memory_order_relaxed); }

private:
    using Sources = Handoff<SliceSource>;

    struct Voice : SampleVoice
    {
        Sources::Ref source;                                    // keeps the audio alive
    };

    SlicerDevice();

    void updateControls();
    void updateSpeed (double beatsPerMinute);
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    int fadeSamples() const                                     { return (int) (values[slicer::fadeOut] * 0.001 * sampleRate); }

    Sources sources;                                            // before the voices, which refer to it
    Handoff<SliceEdits> edits;
    const SliceEdits noEdits;
    VoicePool<Voice, 32> voices;
    SliceList slices;
    std::array<float, slicer::numParameters> values;
    SampleVoice::Controls controls;
    double sampleRate = 48000;
    float bend = 0;
    bool controlsChanged = true, slicesChanged = true;
    std::atomic<float> playhead { 0 };
};
}
