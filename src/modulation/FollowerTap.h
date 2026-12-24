#pragma once

#include "dsp/dynamics/Ballistics.h"
#include "dsp/dynamics/SidechainFilter.h"
#include "modulation/Parameters.h"
#include <array>
#include <atomic>

namespace daw::modulation
{
struct FollowerSettings
{
    float gain = 1;                                     // as a factor
    double attack = 0.005, hold = 0, release = 0.15;    // seconds
    float lowCut = dsp::SidechainFilter::highPassOff, highCut = dsp::SidechainFilter::lowPassOff;
    FollowerMode mode = FollowerMode::peak;

    bool operator== (const FollowerSettings&) const = default;
};

/** Measures the sound that a follower listens to on behalf of one device, and remembers the level
    at every place in the song for as long as the device might still ask.

    The device behind it asks by song position. That gives the same answer however the song is cut
    into blocks and whichever threads do the work. */
class FollowerTap
{
public:
    static constexpr int interval = 32;                 // samples from one remembered level to the next

    /** Message thread, while nothing is processed. Goes on from what it heard before, so that a
        change to the project during playback can't be heard here. */
    void prepare (double sampleRate);

    /** Starts from silence. */
    void forget();

    /** The sound that belongs to a place in the song, counted in samples from its start.
        settingsAt gives the settings at a sample. Without a place, only the latest level counts. */
    template <class SettingsAt>
    void process (const float* left, const float* right, int numSamples, std::int64_t position, bool isPlaying, SettingsAt&& settingsAt)
    {
        // Where playback begins or jumps to, there is no level from the samples before.
        if (isPlaying && position != expected) remember (placeOf (position));
        expected = position + numSamples;

        for (int done = 0; done < numSamples;)
        {
            const auto now = position + done;
            const auto past = (int) (now - placeOf (now) * interval);

            if (past == 0 || done == 0) update (settingsAt (now));
            if (past == 0 && isPlaying) remember (placeOf (now));

            const int length = std::min (numSamples - done, interval - past);
            measure (left + done, right + done, length);
            done += length;
        }

        latest.store ((float) level(), std::memory_order_relaxed);
    }

    /** From 0 to 1. Any thread. */
    float levelAt (std::int64_t position) const;
    float latestLevel() const                           { return latest.load (std::memory_order_relaxed); }

    double rate() const                                 { return sampleRate; }

private:
    static constexpr auto nowhere = std::numeric_limits<std::int64_t>::min();

    struct Level
    {
        std::atomic<std::int64_t> place { nowhere };
        std::atomic<float> value { 0 };
    };

    static constexpr std::size_t numLevels = 8192;      // over a second at the highest sample rate

    std::array<Level, numLevels> levels;
    std::atomic<float> latest { 0 };

    double sampleRate = 0;
    std::int64_t expected = nowhere;
    FollowerSettings settings;
    dsp::SidechainFilter filter;
    dsp::Ballistics ballistics;
    dsp::Ballistics::Settings ballisticSettings, fastSettings, slowSettings;
    dsp::Ballistics fast, slow;                         // their difference tells a hit
    double power = 0, powerCoefficient = 1;
    int holdLeft = 0;
    bool isRising = false;                              // to the top, after a hit
    bool isFresh = true;                                // nothing heard yet

    /** Rounds down, also before the start of the song. */
    static std::int64_t placeOf (std::int64_t sample)   { return (sample - (((sample % interval) + interval) % interval)) / interval; }

    double level() const                                { return ballistics.current(); }
    void update (const FollowerSettings&);
    void apply (const FollowerSettings&);
    void remember (std::int64_t place);
    void measure (const float* left, const float* right, int numSamples);
    double targetFor (double loudness);
};
}
