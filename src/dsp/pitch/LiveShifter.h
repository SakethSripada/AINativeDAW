#pragma once

#include "dsp/grain/GrainSource.h"
#include "dsp/pitch/PitchHistory.h"

namespace daw::dsp
{
/** Changes the pitch of a voice with as little delay as possible, by playing the last few
    milliseconds faster or slower. Whenever that has gained or lost half a period, it goes on one
    whole period away, where the wave is the same. The vowels move with the pitch.

    Where there is no pitch, the sound passes as it is. */
class LiveShifter
{
public:
    /** Allocates nothing. The delay in samples for the lowest voice that is followed. */
    static int latency (const VoicePitchTracker&);

    void prepare (double sampleRate, int latency);
    void reset();

    /** Writes samples, the first of them at a time in the recording. The shift is that of the history
        and semitones on top. */
    void render (const LiveRecording&, const PitchHistory&, double semitones, double time, int numSamples, float* left, float* right);

private:
    static constexpr int stepLength = 16;

    void beginStep (const LiveRecording&, const PitchHistory&, double semitones, double time);
    void jump (const LiveRecording&, double by, double length);

    double sampleRate = 48000, delay = 0;
    double ahead = 0, leaving = 0;                      // of where the output is, for both readers
    double ratio = 1;
    LiveRecording::Speed cutoff = 0, leavingCutoff = 0;
    int within = 0;
    double faded = 1, fadeStep = 1;                     // from the reader that leaves to the other
};
}
