#pragma once

#include "dsp/grain/GrainSource.h"
#include "dsp/pitch/PitchMarks.h"

namespace daw::dsp
{
/** Sings what a voice sang at another pitch without changing the vowels: pitch-synchronous
    overlap and add. A grain of two periods is cut around each mark, and the grains are laid down
    at the new distance. Sound without a pitch, such as breath and consonants, isn't touched.

    Where the pitch is left alone, the grains add up to exactly what they were cut from. */
class PsolaVoice
{
public:
    /** How the voice moves: by a share of the shift in the history, and by semitones on top. */
    struct Motion
    {
        double share = 1, semitones = 0, formantSemitones = 0;
    };

    static constexpr int maxChunk = 128;

    /** How long after a sample arrives it can be played, for the lowest voice that is followed. */
    static int latency (const VoicePitchTracker&);

    void reset();

    /** Adds up to maxChunk samples to the outputs, the first of them at a time in the recording. Fills
        `rest` with how much of the unchanged sound belongs beside it. */
    void render (const LiveRecording&, const PitchMarks&, const PitchHistory&, const Motion&,
                 double time, int numSamples, float* left, float* right, float* rest);

private:
    struct Grain
    {
        double centre, source;                          // when it is played, and the mark it was cut around
        double before, after;                           // lengths of its two halves
        double speed;                                   // above 1 raises the formants
        float gain;
        std::int64_t mark;
        LiveRecording::Speed cutoff;
        bool isWhole = false;                           // its second half is known
    };

    double ratioAt (const PitchHistory&, const Motion&, double time) const;
    void launchDue (const LiveRecording&, const PitchMarks&, const PitchHistory&, const Motion&, double until);
    bool begin (const PitchMarks&, const PitchHistory&, double now);
    std::int64_t nearestMark (const PitchMarks&) const;
    void launch (const LiveRecording&, const PitchMarks&, const PitchHistory&, const Motion&, std::int64_t mark, double before, double now);
    void renderGrain (Grain&, const LiveRecording&, double time, int numSamples, float* left, float* right) const;
    void fadeRest (float target, double from, double length);

    std::array<Grain, 16> grains;
    std::size_t numGrains = 0;
    bool isSinging = false, isFirst = false;            // the first grain of a note comes next
    double centre = 0, start = 0;                       // of the grain that comes next
    double lastCentre = 0;
    std::int64_t lastMark = -1, run = 0;                // that were used

    struct Fade { float from = 1, to = 1; double start = 0, length = 1; } fade;
    float restAt (double time) const;
};
}
