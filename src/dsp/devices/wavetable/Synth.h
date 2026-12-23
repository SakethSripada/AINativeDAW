#pragma once

#include "dsp/devices/wavetable/Voice.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/resample/Halfband.h"
#include "dsp/synth/HeldNotes.h"
#include "dsp/synth/VoicePool.h"

namespace daw::dsp::wavetable
{
class Synth final : public WavetableDevice
{
public:
    std::string_view id() const override                                { return "wavetable"; }
    std::string_view name() const override                              { return "Wavetable"; }
    bool isInstrument() const override                                  { return true; }
    std::span<const ParameterInfo> parameters() const override          { return parameterTable().info; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;

    int latencySamples() const override                                 { return latency; }
    double tailSeconds() const override                                 { return (double) releaseSeconds.load (std::memory_order_relaxed); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override                       { return playingVoices.load (std::memory_order_relaxed); }

    void setUserTable (int oscillator, std::shared_ptr<const Wavetable>) override;

private:
    // Notes (SynthNotes.cpp)
    void handle (const NoteEvent&);
    void noteOn (const NoteEvent&);
    void noteOff (const NoteEvent&);
    void slide (const NoteEvent&);
    void express (const NoteEvent&);
    void startVoice (const NoteEvent&, double glideFrom);
    void moveVoice (Voice&, const NoteEvent&);
    void glideTo (Voice&, double pitch);

    // Sound (Synth.cpp)
    void sharedTick();
    void refreshContext (bool canFade);
    SourceConfig sourceConfig (std::size_t source) const;
    void refreshFilterSlots (bool canFade);
    void updateFreeLfos (const Transport&, int position);
    void renderPiece (int samples);
    void renderVoices (std::span<Voice* const>, int samples);
    void runFilterSlot (std::size_t slot, std::span<Voice* const>, int samples);
    void runFilter (std::size_t slot, std::size_t choice, std::span<Voice* const>, std::span<StereoPiece* const>, int samples);

    int fadeSamples() const                     { return (int) std::lround (0.003 * context.sampleRate); }

    Patch patch;
    std::array<UserTable, numOscillators> userTables;   // before the context and voices, which refer to it
    VoiceContext context;
    VoicePool<Voice, maxVoices> voices;
    std::unique_ptr<float[]> combMemory;

    HeldNotes heldNotes;
    Voice* soloVoice = nullptr;                 // the one that sounds in the single-voice modes
    double lastPitch = 60;
    Random random;

    int samplesToTick = 0;
    float bendTarget = 0, pressureTarget = 0, wheelTarget = 0;  // of the whole keyboard
    std::array<double, numLfos> freeCycles {};  // while the transport stands still
    float parallelShare = 0, parallelStep = 0;  // of the filter routing, which fades between the two

    std::array<VoiceBuffers, FilterBatch::size> buffers;
    std::array<StereoPiece, FilterBatch::size> spareAudio;
    std::array<FilterLane, FilterBatch::size> spareLanes;
    StereoPiece mixed;
    HalfbandIir halfband;

    int latency = 0;
    std::atomic<float> releaseSeconds { 0.05f }, playingVoices { 0 };
};
}
