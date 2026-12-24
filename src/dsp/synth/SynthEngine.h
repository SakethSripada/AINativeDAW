#pragma once

#include "dsp/Processor.h"
#include "dsp/core/Handoff.h"
#include "dsp/resample/Halfband.h"
#include "dsp/synth/HeldNotes.h"
#include "dsp/synth/SynthVoice.h"
#include "dsp/synth/VoicePool.h"

namespace daw::dsp::polysynth
{
/** A polyphonic instrument: notes, voices, modulation and filters. What it lacks is a sound of its
    own, which each instrument adds: controls after the shared ones, and a VoiceSound for every voice. */
class SynthEngine : public Processor
{
public:
    bool isInstrument() const override                                  { return true; }
    std::span<const ParameterInfo> parameters() const override          { return controls.info; }
    std::span<const DataInfo> data() const override                     { return controls.data; }
    const ParameterTable& table() const                                 { return controls; }
    DataResult prepareData (std::size_t index, std::string_view) const final;
    void setData (std::size_t index, std::shared_ptr<const PreparedData>) final;

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;

    int latencySamples() const override                                 { return latency; }
    double tailSeconds() const override                                 { return (double) releaseSeconds.load (std::memory_order_relaxed); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override                       { return playingVoices.load (std::memory_order_relaxed); }

protected:
    explicit SynthEngine (const ParameterTable&);

    /** Called once for each voice, while preparing. */
    virtual std::unique_ptr<VoiceSound> createSound() = 0;

    /** Before every control tick, after the settings have moved. When nothing sounds there is no
        need to fade from what was set before. */
    virtual void refreshSound() = 0;

    /** The most voices that one core can work out with these settings, which come before the wish for more. It
        has to follow from the settings alone, so that a song sounds the same on every machine. */
    virtual int voiceLimit() const                                                  { return maxVoices; }

    /** After a change of what decides how long notes can take to fade. */
    virtual void updateTail();

    /** The texts that the instrument adds, counted from its first. */
    virtual DataResult prepareOwnData (int, std::string_view) const                 { return {}; }
    virtual void setOwnData (int, std::shared_ptr<const PreparedData>)              {}

    /** Whether a route leads to each of the voice's buses, given the filters that are on. */
    std::array<bool, numBuses> busesFor (Route) const;

    Patch patch;
    VoiceContext context;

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

    // Sound (SynthEngine.cpp)
    bool isPlaying();
    void jumpToTargets();
    void sharedTick();
    void refreshContext (bool canFade);
    void refreshFilterSlots (bool canFade);
    void updateFreeLfos (const Transport&, int position);
    void renderPiece (int samples);
    void renderVoices (std::span<Voice* const>, int samples);
    void runFilterSlot (std::size_t slot, std::span<Voice* const>, int samples);
    void runFilter (std::size_t slot, std::size_t choice, std::span<Voice* const>, std::span<StereoPiece* const>, int samples);

    void takeTexts();

    int fadeSamples() const                     { return (int) std::lround (0.003 * context.sampleRate); }

    const ParameterTable& controls;
    VoicePool<Voice, maxVoices> voices;
    std::unique_ptr<float[]> combMemory;

    // What the texts say, on its way to the audio thread.
    struct CurveData final : PreparedData { PointCurve curve; };
    Handoff<ConnectionList> connections;
    std::array<Handoff<CurveData>, numLfos> curves;
    std::array<int, numLfos> curveFades {};     // samples in which an LFO glides to its new curve


    HeldNotes heldNotes;
    Voice* soloVoice = nullptr;                 // the one that sounds in the single-voice modes
    double lastPitch = 60;
    Random random;
    bool isOddNote = false;

    int samplesToTick = 0;
    float bendTarget = 0, pressureTarget = 0, wheelTarget = 0;  // of the whole keyboard
    std::array<double, numLfos> freeCycles {};  // while the transport stands still
    float parallelShare = 0, parallelStep = 0;  // of the filter routing, which fades between the two

    std::array<VoiceBuffers, FilterBatch::size> buffers;
    std::array<StereoPiece, FilterBatch::size> spareAudio;
    std::array<FilterLane, FilterBatch::size> spareLanes;
    StereoPiece mixed;
    HalfbandIir halfband;
    VoiceDcBlocker dcBlocker;                   // for what notes leave that end before their own has settled

    int latency = 0;
    std::atomic<float> releaseSeconds { 0.05f }, playingVoices { 0 };
};
}
