#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::arp
{
/** What one step of the pattern plays. */
struct Step
{
    enum class Kind : std::uint8_t
    {
        next,                           // the next note in the chosen order
        chord,                          // all keys at once
        key,                            // always the same key
        tie,                            // the note before goes on
        rest
    };

    Kind kind = Kind::next;
    int key = 0;                        // 0 is the lowest
    int octave = 0;
    float velocity = 1;                 // times the key's
    int times = 1;                      // struck this often within the step
    float chance = 1;

    bool operator== (const Step&) const = default;
};

/** The steps, which start again after the last.

    As text, steps have spaces between them: x next note, c chord, 1 to 16 a key counted from the lowest,
    _ hold, - rest. After it can stand ^ or v for an octave up or down, !80 for 80 % velocity, *3 to
    strike three times and ?50 to play half of the time. */
struct Pattern final : PreparedData
{
    static constexpr int maxSteps = 32;

    std::array<Step, maxSteps> steps {};
    std::array<int, maxSteps> nextBefore {};        // how many steps before this one take the next note
    int size = 1, numNext = 1;

    /** How many ties follow a step. */
    int tiesAfter (int step) const;
};

/** Empty text is a pattern of one step that takes the next note. */
DataResult parsePattern (std::string_view);
std::string printPattern (std::span<const Step>);
}
