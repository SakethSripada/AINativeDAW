#pragma once

#include "dsp/core/Double2.h"
#include <array>

namespace daw::dsp::amp
{
/** The parts of a passive network of three knobs, in ohms and farads. */
struct ToneParts
{
    double treble, bass, middle, slope;                 // resistors
    double trebleCap, bassCap, middleCap;
};

/** The tone controls that sit between the tubes of most guitar amplifiers. They only take away, and each
    changes what the others do. From the analysis of the network: its transfer function has three poles and
    three zeros, whose places follow from the knobs. */
class ToneStack
{
public:
    /** Of 1, s, s² and s³. */
    struct Analog { std::array<double, 4> above {}, below { 1, 0, 0, 0 }; };

    /** The knobs go from 0 to 1. The bass has a logarithmic pot, as usual. */
    static Analog analogFor (const ToneParts&, double treble, double middle, double bass);
    static double gainDb (const Analog&, double hz);

    void reset()                                        { state = {}; }
    void set (const Analog&, double sampleRate);

    Double2 process (Double2 x)
    {
        const Double2 y = x * b[0] + state[0];
        for (std::size_t i = 0; i < 2; ++i) state[i] = x * b[i + 1] - y * a[i + 1] + state[i + 1];
        state[2] = x * b[3] - y * a[3];
        return y;
    }

private:
    std::array<double, 4> b { 1, 0, 0, 0 }, a { 1, 0, 0, 0 };
    std::array<Double2, 3> state {};
};
}
