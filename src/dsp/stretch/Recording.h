#pragma once

#include <cstdint>

namespace daw::dsp
{
/** Audio that can be read from any place, so that a long file never has to be in memory.
    For message and background threads. */
class Recording
{
public:
    static constexpr int maxChannels = 2;

    Recording (int channels, std::int64_t frames, double sampleRate) : numChannels (channels), numFrames (frames), rate (sampleRate) {}
    virtual ~Recording() = default;

    int channels() const                { return numChannels; }
    std::int64_t frames() const         { return numFrames; }
    double sampleRate() const           { return rate; }

    /** Fills every channel. Silent before the start and after the end. */
    virtual void read (std::int64_t start, int count, float* const* destination) = 0;

private:
    int numChannels;
    std::int64_t numFrames;
    double rate;
};
}
