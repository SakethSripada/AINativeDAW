#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/vocoder/BandVocoder.h"
#include "dsp/devices/vocoder/CarrierSynth.h"
#include "dsp/devices/vocoder/Consonants.h"
#include "dsp/devices/vocoder/MouthVocoder.h"

namespace daw::dsp
{
/** Makes a synth, or another track, speak with the voice that comes in. */
class VocoderDevice final : public Processor
{
public:
    enum Meter { inputMeter, outputMeter };

    VocoderDevice();

    std::string_view id() const override                        { return "vocoder"; }
    std::string_view name() const override                      { return "Vocoder"; }
    bool takesNotes() const override                            { return true; }
    bool hasSidechain() const override                          { return true; }
    bool followsKey() const override                            { return true; }
    std::span<const ParameterInfo> parameters() const override  { return vocoder::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    double tailSeconds() const override                         { return 2.0; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

    /** Any thread: how loud the voice is in a band of the Bands engine, as a gain. */
    float bandLevel (int band) const                            { return bands.level (band); }

private:
    static constexpr int tick = 16;
    static_assert (tick == CarrierSynth::tick && tick == BandVocoder::tick);

    void applyParameters();
    void updateIdleNotes();
    void processChunk (EffectFrame::Chunk&);
    void processPiece (EffectFrame::Chunk&, int start, int numSamples);
    void takeEvents (int before);

    std::array<float, vocoder::count> values {};
    bool isMouth = false;                                       // since prepare()
    int latency = 0;

    EffectFrame frame;
    CarrierSynth synth;
    CarrierSynth::Settings synthSettings;
    BandVocoder bands;
    BandVocoder::Settings bandSettings;
    MouthVocoder mouth;
    MouthVocoder::Settings mouthSettings;
    Consonants consonants;
    LinearSmoother hiss, fromSidechain, opening;

    std::span<const NoteEvent> events;                          // of this block that are still to come
    Transport song;
    int within = 0;                                             // the current tick
};
}
