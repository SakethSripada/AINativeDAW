#pragma once

#include "dsp/core/Double2.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
/** The colour of a transformer. The magnetic flux in its core is the voltage added up over
    time, so low notes reach the limits of the iron long before high ones do. For a sine the
    third harmonic falls by 40 dB for each decade of frequency, and rises by 2 dB relative to
    the note for each dB of level. No curve that looks at one sample at a time can do that.

    The output is the rate of change of the saturated flux, G (flux), with
    G (f) = atan (sqrt (3k) f) / sqrt (3k) = f - k f^3 + ... The chain rule gives that without
    taking differences between samples. */
class IronCore
{
public:
    void prepare (double sampleRate)
    {
        const double tuning = pi * referenceHz / sampleRate;
        input = tuning;
        leak = tuning * leakShare;
        reset();
    }

    void reset()                                        { flux = lastInput = {}; }

    Double2 process (Double2 x)
    {
        // The trapezoidal rule for flux' = w (x - leakShare flux).
        flux = (flux * (1.0 - leak) + (x + lastInput) * input) * Double2 (1.0 / (1.0 + leak));
        lastInput = x;

        const Double2 bend = flux * flux * (3.0 * depth);
        return x - (x - flux * leakShare) * bend / (bend + 1.0);
    }

private:
    static constexpr double referenceHz = 100;          // where flux and voltage are the same size
    static constexpr double leakShare = 5.0 / referenceHz;      // the flux forgets below 5 Hz, or an offset would build up
    static constexpr double depth = 0.05;

    Double2 flux, lastInput;
    double input = 0, leak = 0;
};
}
