#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/tune/TuneParameters.h"
#include "dsp/pitch/LiveShifter.h"
#include "dsp/pitch/PsolaVoice.h"

namespace daw::dsp
{
/** Moves a sung voice to the notes of the key, from a correction nobody hears to the hard effect.
    Where there is no single clear pitch, as in breath, consonants, chords and noise, it passes the
    sound as it is. */
class TuneDevice final : public Processor
{
public:
    enum Meter { sungMeter, noteMeter, inputMeter, outputMeter };

    TuneDevice();

    std::string_view id() const override                        { return "tune"; }
    std::string_view name() const override                      { return "Tune"; }
    bool takesNotes() const override                            { return true; }
    bool followsKey() const override                            { return true; }
    std::span<const ParameterInfo> parameters() const override  { return tune::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }
    int latencySamples() const override                         { return latency; }
    double tailSeconds() const override                         { return 0.05; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

    /** The sung pitch and the pitch that comes out, in semitones, `traceRate` times a second. Below zero there is none. */
    AudioTap& pitchTrace()                                      { return trace; }
    double traceRate() const                                    { return readingsPerSecond; }

private:
    void applyParameters();
    void processChunk (EffectFrame::Chunk&);
    void render (const EffectFrame::Chunk&, int start, int numSamples);
    void showPitch();

    std::array<float, tune::count> values {};
    bool isLive = false;                                        // since prepare()
    int latency = 0;
    double readingsPerSecond = 250;

    EffectFrame frame;
    SungInput voice;
    PsolaVoice natural;
    LiveShifter live;
    PitchCorrector::Settings settings;
    PsolaVoice::Motion motion;
    HeldNotes held;
    std::span<const NoteEvent> events;                          // of this block that are still to come
    Transport song;
    AudioTap trace;
};
}
