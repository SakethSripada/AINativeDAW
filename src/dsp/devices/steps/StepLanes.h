#pragma once

#include "dsp/Processor.h"
#include <array>
#include <string>

/** The patterns of the step effects: six rows of numbers, one number for each step. */
namespace daw::dsp::steps
{
enum Lane : std::size_t { volume, filter, pan, pitch, repeat, reverse, numLanes };

struct LaneInfo
{
    std::string_view id, name;
    float min, max, neutral;            // neutral leaves the sound as it is
    float step;                         // between two values that can be drawn
};

inline constexpr std::array<LaneInfo, numLanes> lanes
{{
    { "volume", "Volume", 0, 100, 100, 1 },
    { "filter", "Filter", -100, 100, 0, 1 },
    { "pan", "Pan", -100, 100, 0, 1 },
    { "pitch", "Pitch", -24, 24, 0, 1 },
    { "repeat", "Repeat", 1, 8, 1, 1 },
    { "reverse", "Reverse", 0, 1, 0, 1 }
}};

/** One row. Rows may differ in length, so that they drift against each other. */
struct LaneSteps final : PreparedData
{
    static constexpr int most = 32;

    std::array<float, most> values {};
    int size = 1;

    /** For any step of the song, also those before its start. */
    float at (std::int64_t step) const
    {
        const auto place = step % size;
        return values[(std::size_t) (place < 0 ? place + size : place)];
    }
};

/** Up to 32 numbers with spaces between them; a dot leaves a step alone, and no text all of them. */
DataResult parseLane (Lane, std::string_view text);

/** The text for a row. */
std::string printLane (Lane, std::span<const float> values);
}
