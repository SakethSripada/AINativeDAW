#pragma once

#include <array>
#include <cstddef>

namespace daw::dsp
{
/** How the copies of a unison differ. Shares are 0 to 1. */
struct UnisonSpread
{
    float detuneCents = 0;                  // of the outermost copies
    float detuneCurve = 1;
    float blend = 0.75f;                    // 0 is the center only, 0.75 all alike, 1 the sides only
    float stereo = 0;

    bool operator== (const UnisonSpread&) const = default;
};

/** What that means for each copy. Together they are as loud as one alone. */
struct UnisonLayout
{
    static constexpr int maxCopies = 16;

    // With room for one more, that belongs to the center.
    std::array<float, maxCopies + 1> ratio {}, left {}, right {};
    std::array<float, maxCopies + 1> place {};          // -1 to 1; the center comes first, then pairs moving outward

    void arrange (int copies, const UnisonSpread&);
};
}
