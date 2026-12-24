#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/dynamics/SidechainFilter.h"

namespace daw::dsp
{
struct DeesserParameters
{
    enum Index { mode, threshold, range, low, high, lookahead, listen, mix, output, bypass, count };

    enum Mode { shelf, band, whole, spectral };

    static constexpr std::string_view modes[] { "Shelf", "Band", "Whole sound", "Spectral" };
    static constexpr std::string_view lookaheads[] { "Off", "1 ms", "2 ms", "5 ms", "10 ms", "15 ms" };
    static constexpr double lookaheadSeconds[] { 0, 0.001, 0.002, 0.005, 0.01, 0.015 };

    // A shelf does half its work at its corner, so this puts nearly all of it where the hiss begins.
    static constexpr double shelfCorner = 0.7;

    // A bell does half its work at its edges, so it has to be wider than the hiss.
    static constexpr double bandWidth = 2.2;

    /** High stays at least this far above Low. */
    static constexpr float narrowest = 1.2f;

    static constexpr ParameterInfo table[]
    {
        common::choice ("mode", "Mode", modes, shelf,
                        "Shelf turns down everything above Low, Band only what lies between Low and High, and Whole sound the voice in one piece. "
                        "Spectral takes out just the whistling tones of an S between Low and High and leaves its breath; it needs 15 ms to find them, so use it with Lookahead."),
        { "threshold", "Threshold", -24, 0, -12, Unit::decibels, Scale::linear, {},
          "How much of the sound must be hiss before it is turned down. It compares the highs with the whole voice, "
          "so it works the same on whispers and shouts. Lower catches more." },
        { "range", "Range", 0, 24, 8, Unit::decibels, Scale::linear, {},
          "The most an S is turned down. Too much makes a singer lisp." },
        { "low", "Low", 2000, 10000, 5000, Unit::hertz, Scale::logarithmic, {},
          "Where the hiss begins. Around 4 kHz suits deep voices, 6 kHz and more high ones." },
        { "high", "High", 5000, 20000, 20000, Unit::hertz, Scale::logarithmic, {},
          "Where the hiss ends. Lower leaves air and cymbals out of it. Off at the maximum." },
        common::choice ("lookahead", "Lookahead", lookaheads, 2,
                        "Delays the sound a little so that the start of an S is caught as well.", false),
        common::toggle ("listen", "Listen", false, "Plays only what is taken away. You should hear hiss and no words."),
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
