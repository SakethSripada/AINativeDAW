#pragma once

#include "dsp/control/RandomLfo.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/harmony/HarmonyParameters.h"
#include "dsp/pitch/PsolaVoice.h"

namespace daw::dsp
{
/** Up to four more singers made from one. Their notes are counted from the note the singer means, not from
    the pitch as sung, so they stay in tune when the lead doesn't. */
class HarmonyDevice final : public Processor
{
public:
    static constexpr std::size_t numVoices = harmony::numVoices;
    enum Meter { sungMeter, inputMeter, outputMeter, firstVoiceMeter };

    HarmonyDevice();

    std::string_view id() const override                        { return "harmony"; }
    std::string_view name() const override                      { return "Harmony"; }
    bool takesNotes() const override                            { return true; }
    bool followsKey() const override                            { return true; }
    std::span<const ParameterInfo> parameters() const override  { return harmony::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    double tailSeconds() const override                         { return 0.15; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

private:
    using Ramp = EffectFrame::Ramp;

    struct Voice
    {
        PsolaVoice singer;
        PsolaVoice::Motion motion;
        SincDelayLine line;
        SoftSmoother delay;                             // in samples, once for each reading
        double nowDelay = 0, delayStep = 0;
        RandomLfo lateness, wander;
        LinearSmoother left, right;
        LinearSmoother entry;                           // what goes into the delay, when the voice has just come in
        std::int32_t heldNote = 0;                      // the id of the key it sings, or 0
        double heldPitch = 60;
        std::atomic<float> shown { -1 };
    };

    float setting (std::size_t voice, harmony::Voice v) const    { return values[harmony::indexOf (voice, v)]; }
    bool isPlaying() const                                          { return (int) values[harmony::mode] == harmony::played; }

    void applyParameters();
    void takeEvents (int before);
    void shareNotes();
    void updateVoices (bool isFirst);
    double intervalFor (std::size_t voice, double note) const;
    void processChunk (EffectFrame::Chunk&);
    void render (const EffectFrame::Chunk&, int start, int numSamples);

    std::array<float, harmony::count> values {};
    double sampleRate = 48000;
    int latency = 0;

    EffectFrame frame;
    SungInput input;
    PitchCorrector::Settings settings;
    keysetting::Key key;
    std::array<Voice, numVoices> voices;
    LinearSmoother leadGain, speechGain;
    HeldNotes held;
    std::span<const NoteEvent> events;                          // of this block that are still to come
    Transport song;
};
}
