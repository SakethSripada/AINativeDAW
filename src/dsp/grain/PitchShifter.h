#pragma once

#include "dsp/grain/GrainSource.h"

namespace daw::dsp
{
/** Shifts the pitch of a stereo signal without changing its length, one sample at a time, so
    that it can sit inside a feedback loop.

    Two readers take turns. Each runs through the recent past at the wanted speed, and before it
    gets too close or falls too far behind, the other begins at a place where the waves line up
    and fades in. That keeps single notes and chords steady. Drums get doubled by up to a
    grain's length. At a shift of zero this is a plain delay of 12 samples. */
class PitchShifter
{
public:
    static constexpr float mostSemitones = 24;

    /** Allocates. Longer grains suit chords and pads, shorter ones voices and drums. */
    void prepare (double sampleRate, double grainSeconds = 0.08);
    void reset();

    /** Glides over a few milliseconds. */
    void setSemitones (float semitones);

    StereoFrame process (float left, float right);

private:
    struct Match
    {
        double position = 0;
        float likeness = 0;                             // 1 when the waves agree, 0 when unrelated
    };

    void beginNextGrain();
    Match findMatch (double newest, double reference);
    int findRoughLag (std::int64_t first, std::int64_t reference);
    float compare (std::int64_t a, std::int64_t b) const;
    double nextPosition (double from) const;
    StereoFrame at (std::int64_t frame) const           { return recording.readFinely ((double) frame, 0); }

    LiveRecording recording;
    LiveRecording::Speed cutoff = 0;
    std::array<std::vector<float>, 2> past;             // room for findRoughLag()
    double speed = 1, wantedSpeed = 1, glide = 1;
    int stepLength = 1, fadeLength = 1, longestLag = 0; // a grain lasts for a step and a fade
    int age = 0;                                        // of the newer reader
    double position = 0, fadingPosition = 0;
    float likeness = 1;
};
}
