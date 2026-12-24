#pragma once

#include "dsp/impulse/Impulse.h"

namespace daw::dsp
{
/** A guitar or bass speaker in its box, in front of a microphone. */
struct CabinetBody
{
    static constexpr std::string_view names[] { "Off", "1x8 Practice", "1x12 Open", "2x12 Open", "4x12 Closed", "4x12 Dark", "8x10 Bass" };
    static constexpr std::size_t numCabinets = std::size (names) - 1;

    int cabinet = 3;                                    // a place in the names, not Off
    double position = 0.3;                              // of the microphone, from the middle of the cone, 0, to its edge, 1
    double distance = 0;                                // from the cloth, 0, to a meter away, 1
    double room = 0;                                    // share of the sound that the room gives back

    /** What it lets through at a frequency, in dB, without the room. */
    static double gainDb (const CabinetBody&, double hz);
};

/** With a spread, 0 to 1, each side hears a microphone of its own. */
ImpulsePtr makeCabinet (const CabinetBody&, double spread);
}
