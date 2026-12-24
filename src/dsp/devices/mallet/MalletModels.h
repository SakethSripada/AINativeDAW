#pragma once

#include "dsp/devices/mallet/MalletParameters.h"

namespace daw::dsp::mallet
{
/** How the shape of a mode depends on where the bar is struck. */
enum class Shape
{
    freeBar,                // loose at both ends, as on a marimba
    fixedBar,               // held at one end and touched at the other
    round,                  // bells, glasses and pans, where the edge just gives more overtones
    string
};

/** One tone of something struck, beside the note that is played. */
struct Mode
{
    double ratio = 1;
    float level = 0;        // when struck by something that has all overtones in it
    float seconds = 0;      // to fade by 60 dB, at middle C
};

/** A body that rings along with whatever stands on it. */
struct BodyMode
{
    double hz = 0;
    float level = 0, width = 0;     // width in Hz
};

/** What tells the instruments apart. Strings have no list of modes, because theirs follow from the
    tension: whole multiples of the note, pushed apart by the stiffness of the material. */
struct Build
{
    Shape shape = Shape::round;
    std::array<Mode, 8> modes {};
    double shorter = 0.5;                   // octaves by which the time falls for each octave of the key
    double contact = 0.001;                 // seconds, for a medium mallet at middle C
    double contactPerOctave = 0.4;          // how much shorter it is an octave above
    double split = 0;                       // Hz between the two halves of a mode in something not quite round
    float gain = 1;

    double noiseHz = 1000, noiseSeconds = 0.02;
    float noiseLevel = 0.1f;
    std::array<BodyMode, 6> body {};

    // Strings
    double inharmonicity = 0;               // at middle C
    double seconds = 4;                     // of the lowest mode at middle C
    double highLoss = 0;                    // what the air and the material add at 1 kHz, in 1/s
    double lean = 1;                        // 1 for a string on a bridge, more for a duller one
};

const Build& buildOf (int model);

/** What a mode gets from a stroke at a place from the middle (0) to the end (1), beside one at 0.4. */
double shapeAt (Shape, int mode, double position);
}
