#pragma once

#include "dsp/analysis/OnsetDetector.h"
#include <array>
#include <optional>

namespace daw::dsp
{
/** Audio to slice, what is known about its rhythm, and the edits a user made. Edits refer to
    places in the audio rather than slice numbers, so they survive a change of settings. */
struct SliceSource
{
    /** Applies to whichever slice contains the frame. */
    struct Tweak
    {
        std::int64_t frame = 0;
        float gain = 1, pan = 0, semitones = 0;
        bool reverse = false;
        std::optional<float> fadeInSeconds {}, fadeOutSeconds {};       // unset uses the device's
    };

    std::shared_ptr<const SampleBuffer> audio;
    RhythmAnalysis rhythm;
    double beatsPerMinute = 0;                          // what the audio is taken to be; 0 if unknown
    std::int64_t firstBeat = 0;
    std::int64_t firstSound = 0;                        // where the leading silence ends
    std::vector<std::int64_t> added, removed;           // slice starts, in frames
    std::vector<Tweak> tweaks;

    /** Message or background thread. Analyses the audio. */
    static std::shared_ptr<SliceSource> analyse (std::shared_ptr<const SampleBuffer>);
};

enum class SliceMode { transients, grid, equal, manual };

struct SliceSettings
{
    SliceMode mode = SliceMode::transients;
    float sensitivity = 50;
    double gridBeats = 0.5;
    int parts = 16;
    double shortestSeconds = 0.04;                      // for transients only

    bool operator== (const SliceSettings&) const = default;
};

struct Slice
{
    std::int64_t start = 0, end = 0;
};

/** Up to 128 slices in order, one per key. */
class SliceList
{
public:
    static constexpr std::size_t capacity = 128;

    std::size_t size() const                            { return count; }
    const Slice& operator[] (std::size_t i) const       { return slices[i]; }
    const Slice* begin() const                          { return slices.data(); }
    const Slice* end() const                            { return slices.data() + count; }

private:
    friend SliceList findSlices (const SliceSource&, const SliceSettings&);

    std::array<Slice, capacity> slices {};
    std::size_t count = 0;
};

/** Any thread, including the audio thread: doesn't allocate, and takes time in proportion to
    the number of onsets. The interface calls this too, to draw the slices the device plays. */
SliceList findSlices (const SliceSource&, const SliceSettings&);
}
