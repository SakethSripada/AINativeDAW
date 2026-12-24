#pragma once

#include "dsp/impulse/Impulse.h"
#include "dsp/impulse/ResponseMath.h"

namespace daw::dsp
{
/** A box with two sources and two microphones in it. Its first reflections come from mirror images of
    the sources, as sound in a room does, and what the walls scatter grows into a tail of noise. Both
    lose their energy at the same rate in each octave, so the one goes over into the other. */
struct RoomSpace
{
    std::array<double, 3> meters { 6, 5, 3 };           // length, width, height
    double seconds = 0.5;                               // to fall by 60 dB in the middle of the spectrum
    std::array<double, 4> decay { 1, 1, 0.8, 0.5 };     // times that at 63 Hz, 500 Hz, 4 kHz and 16 kHz
    double scatter = 0.3;                               // of what hits a wall
    double distance = 0.4;                              // between sources and microphones, as a share of the length
    double spread = 0.3;                                // between the two sources, as a share of the width
    double microphones = 0.3;                           // meters between them
    double brightness = 0;                              // dB per octave, from 500 Hz
    double swell = 0;                                   // seconds that the tail takes to come up; 0 as in a real room
};

ImpulsePtr makeRoom (const RoomSpace&, unsigned seed);
}
