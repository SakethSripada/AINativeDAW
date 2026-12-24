#pragma once

#include "dsp/core/Handoff.h"
#include "dsp/devices/arp/ArpKeys.h"
#include "dsp/devices/arp/ArpOrder.h"
#include "dsp/devices/arp/ArpPattern.h"

namespace daw::dsp
{
/** Plays the notes of a held chord one after the other.

    While the song plays, steps lie on its grid, so an arpeggio is in time wherever playback starts and
    whatever moves its rate. While it stands still, steps count from the first key. */
class ArpDevice final : public Processor
{
public:
    enum Parameter : std::size_t { order, rate, isFree, hertz, gate, octaves, swing, hold, restart, velocity, loudness, seed, bypass, numParameters };

    ArpDevice();

    std::string_view id() const override                        { return "arp"; }
    std::string_view name() const override                      { return "Arpeggiator"; }
    bool changesNotes() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override;
    std::span<const DataInfo> data() const override;
    DataResult prepareData (std::size_t, std::string_view text) const override      { return arp::parsePattern (text); }
    void setData (std::size_t, std::shared_ptr<const PreparedData>) override;

    void prepare (const Setup& s) override                      { sampleRate = s.sampleRate; reset(); }
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override {}
    void processNotes (Block&, NoteOutput&) override;

    /** The step of the pattern that played last, from 1; 0 when nothing plays. */
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override               { return shownStep.load (std::memory_order_relaxed); }

private:
    /** Turns samples of this block into beats and back. */
    /** Beats of the song or, while it stands still, since the first key. A free arpeggiator counts its
        steps instead, so that nothing jumps when the tempo or its speed changes. */
    struct Clock
    {
        double start = 0, perSample = 0;
        bool isSong = false;

        double beatAt (int sample) const                        { return start + sample * perSample; }

        /** The first sample after a beat. Notes that the host puts exactly on the beat are rounded to this
            sample or the one before, so a chord and its release always count before the step they are on. */
        int sampleAfter (double beat) const;
    };

    struct Voice
    {
        std::int32_t id = 0;                                    // 0 until it starts
        NoteEvent note;
        double start = 0, end = 0;
    };

    std::array<float, numParameters> values {};
    double sampleRate = 48000;
    Handoff<arp::Pattern> pattern;
    std::atomic<float> shownStep { 0 };

    arp::Keys keys;
    std::array<Voice, 256> voices;
    std::size_t numVoices = 0;
    std::int32_t nextId = -1;

    double ownBeat = 0, expectedBeat = 0, lastStepBeat = 0;     // steps are named by their beat before swing
    double currentLength = 0;                                   // of a step
    double notBefore = 0;                                       // when the chord came, if that was after its first step
    std::int64_t count = 0, chordStep = 0;                      // steps played since the restart, and the step it was at
    int lastPlace = -1;
    bool wasSong = false, isLost = true, wasLastStepHeard = false;

    double stepBeats() const;
    double swungBeat (std::int64_t step, double length) const;
    Clock clockFor (const Transport&, NoteOutput&);
    void skipToNow (const Clock&, double stepLength);
    void handle (const NoteEvent&, Clock&, double stepLength, NoteOutput&);
    void press (const NoteEvent&, Clock&, double stepLength, NoteOutput&);
    void play (std::int64_t step, double beat, double stepLength);
    void add (const NoteEvent& key, const arp::Step&, float pitch, float strength, double beat, double stepLength, double length);
    float loudnessOf (const NoteEvent&, double place) const;
    void startVoice (Voice&, int sample, NoteOutput&);
    void endVoices (int sample, NoteOutput&);
};
}
