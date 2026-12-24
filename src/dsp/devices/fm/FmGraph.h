#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include <cstdint>

namespace daw::dsp::fm
{
/** Which operators modulate which, and what follows from that: who has to be worked out first, and who
    goes in a circle. Small enough to be worked out again on the audio thread whenever it changes. */
struct Graph
{
    /** For each operator, a bit for every one that modulates it. */
    using Inputs = std::array<std::uint8_t, numOperators>;

    /** Operators that depend on each other, highest number first, or a single one. */
    struct Step
    {
        std::array<std::uint8_t, numOperators> members {};
        std::uint8_t numMembers = 0;
        bool isLoop = false;
    };

    std::array<Step, numOperators> steps;       // those that others need come first
    int numSteps = 0;
    std::uint8_t needed = 0;                    // a bit for each operator that is in a step

    /** Only what leads to one of the operators that are heard is taken in. */
    static Graph of (const Inputs&, std::uint8_t heard);
};
}
