#pragma once

#include "dsp/core/Math.h"
#include <array>

namespace daw::dsp::organ
{
constexpr int numWheels = 91;

/** The note, counted as on a keyboard, that a wheel comes closest to. The first is a low C. */
constexpr int keyOfWheel (int wheel)        { return wheel + 24; }
constexpr int wheelOfKey (int key)          { return key - 24; }

/** One shaft that turns 20 times a second drives a wheel with teeth for every note through one of
    twelve pairs of gears. Their ratios are whole numbers, so no note is quite in tune, but none is off
    by more than two cents. */
inline double hzOfWheel (int wheel)
{
    struct Gears { int driving, driven; };
    constexpr std::array<Gears, 12> gears { { { 85, 104 }, { 71, 82 }, { 67, 73 }, { 105, 108 }, { 103, 100 }, { 84, 77 },
                                              { 74, 64 }, { 98, 80 }, { 96, 74 }, { 88, 64 }, { 67, 46 }, { 108, 70 } } };

    if (wheel < 0 || wheel >= numWheels) return pitchToHz (keyOfWheel (wheel));

    // Two teeth in the lowest octave, twice as many in each above. The last seven have 192, which
    // sounds a fifth above 128, on the gears of the notes a fifth below.
    const int octave = wheel / 12, note = wheel % 12;
    const auto ratio = [&] (int n) { return (double) gears[(std::size_t) n].driving / gears[(std::size_t) n].driven; };
    if (wheel >= 84) return 20.0 * 192.0 * ratio (note + 5);
    return 20.0 * (2 << octave) * ratio (note);
}

/** Where an organ that has only these wheels gets a note from that it lacks. */
constexpr int folded (int wheel)
{
    while (wheel >= numWheels) wheel -= 12;
    while (wheel < 0) wheel += 12;
    return wheel;
}
}
