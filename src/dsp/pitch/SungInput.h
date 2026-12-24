#pragma once

#include "dsp/grain/GrainSource.h"
#include "dsp/pitch/PitchCorrector.h"
#include "dsp/pitch/PitchMarks.h"

namespace daw::dsp
{
/** One singer as an effect gets to hear them: the sound of the last moments, its pitch, and where that
    pitch should go. Everything that sings along reads from here.

    Readings arrive at fixed distances in time. To give the same result for blocks of any size, write up to the
    next reading, render as many samples, and then call update(). */
class SungInput
{
public:
    /** What people sing between, as offered in the interface. */
    enum class Range { any, low, middle, high };
    static constexpr std::string_view rangeNames[] { "Any Voice", "Low Voice", "Middle Voice", "High Voice" };
    static VoiceRange hertzOf (Range);

    /** Allocates. */
    void prepare (double sampleRate, Range);
    void reset();

    /** How many samples may be written before the next reading. */
    int untilReading() const                            { return tracker.hop() - sinceReading; }
    void write (const float* left, const float* right, int numSamples);

    /** Does nothing between two readings, and otherwise returns true. */
    bool update (const PitchCorrector::Settings&, const HeldNotes&);

    const VoicePitchTracker& pitch() const              { return tracker; }
    const LiveRecording& sound() const                  { return recording; }
    const PitchHistory& history() const                 { return readings; }
    const PitchMarks& marks() const                     { return periods; }

    /** Any thread: the pitch now and the note it is drawn to, in semitones, or nothing below zero. */
    float sungNote() const                              { return sung.load (std::memory_order_relaxed); }
    float chosenNote() const                            { return chosen.load (std::memory_order_relaxed); }

private:
    double sampleRate = 48000;
    VoicePitchTracker tracker;
    LiveRecording recording;
    PitchHistory readings;
    PitchMarks periods;
    PitchCorrector corrector;
    int sinceReading = 0;
    std::atomic<float> sung { -1 }, chosen { -1 };
};
}
