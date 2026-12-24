#pragma once

#include "dsp/impulse/Impulse.h"

namespace daw::dsp
{
/** A hanging sheet of metal, driven at two places and heard at two others. High notes run faster
    through it than low ones, which is what makes the start of a plate sound like a soft whip. */
struct PlateSpace
{
    double length = 2, width = 1;                       // meters
    double stiffness = 0.77;                            // of steel half a millimeter thick, in m²/s
    double lowSeconds = 4, highSeconds = 1.4;           // to fall by 60 dB, below 200 Hz and at 10 kHz
    double brightness = 0;                              // dB per octave, from 1 kHz
};

ImpulsePtr makePlate (const PlateSpace&, unsigned seed);

/** Coils between two transducers. Each round trip smears a click into a longer chirp. */
struct SpringSpace
{
    std::array<double, 3> delays { 0.033, 0.041, 0.037 };       // seconds for one way, a coil each
    double cutoff = 4300;                               // Hz, above which a coil carries next to nothing
    double seconds = 2.2;                               // to fall by 60 dB
    double looseness = 0.2;                             // how unevenly the coils are wound, 0 to 1
    double wash = 0.15;                                 // share of the diffuse sound of the case
};

ImpulsePtr makeSprings (const SpringSpace&, unsigned seed);
}
