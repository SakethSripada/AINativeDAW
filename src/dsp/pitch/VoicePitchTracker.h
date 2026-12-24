#pragma once

#include "dsp/pitch/SelfSimilarity.h"
#include <optional>

namespace daw::dsp
{
struct VoiceRange
{
    double lowestHz = 70, highestHz = 1000;
};

/** The pitch of a voice around one moment. */
struct PitchReading
{
    double time = 0;                                    // counted in samples since the start
    double period = 0;                                  // in samples; the last one known while there is none
    float clarity = 0;                                  // 0 to 1
    bool isVoiced = false;
};

/** Follows the pitch of one voice while it is sung. It takes one sample at a time and gives a
    reading every few milliseconds.

    Each reading takes two steps. A long window finds the period among all that are possible, and
    whether there is one. Then the newest few milliseconds are compared with those one period
    before, which measures the period at a moment as recent as it can be known. */
class VoicePitchTracker
{
public:
    /** Allocates. */
    void prepare (double sampleRate, VoiceRange);
    void reset();

    /** True when there is a new reading. That happens every hop() samples. */
    bool push (float x);

    const PitchReading& reading() const                 { return latest; }
    int hop() const                                     { return hopLength; }

    /** How long after a moment its reading can come, for the lowest voice, in samples. */
    double longestDelay() const;

    double longestPeriod() const                        { return (double) (longestLag * (std::size_t) factor); }

    /** Audio as it is measured: without what a pitch doesn't need, and at a lower rate. */
    struct Measured
    {
        const std::vector<float>* audio;                // a ring whose size is a power of two
        std::int64_t written;
        double samplesPerFrame, delay;                  // frame n lies at n * samplesPerFrame - delay

        float at (std::int64_t n) const                 { return (*audio)[(std::size_t) n & (audio->size() - 1)]; }
        double frameAt (double time) const              { return (time + delay) / samplesPerFrame; }
    };

    Measured measured() const                           { return { &ring, frames, (double) factor, filterDelay() }; }

private:
    struct Fine { double lag, clarity, center; };

    double filterDelay() const                          { return 0.5 * (double) (taps.size() - 1); }
    void analyze();

    struct Found
    {
        double lag;                                     // 0 if there is none
        double known;                                   // the period that was going on, if this one is a multiple that fits better
    };

    Found findPeriod() const;

    Fine refine (double lag) const;

    double rate = 48000;                                // of the reduced audio
    int factor = 2, hopLength = 128, untilHop = 0;
    std::size_t shortestLag = 0, longestLag = 0, window = 0;
    std::vector<float> taps, newest;                    // of the filter before the rate is reduced
    std::size_t newestAt = 0;
    int untilFrame = 0;
    std::vector<float> ring, recent;
    std::int64_t frames = 0, samples = 0;
    std::optional<SelfSimilarity> similarity;
    PitchReading latest;
    double period = 0;                                  // in frames
    int jumps = 0;                                      // readings in a row that were far from the last pitch
    int longer = 0;                                     // readings in a row where a multiple of the period fitted better
    int unclear = 0;                                    // readings in a row that were hardly alike
};
}
