#include "dsp/delay/SincTable.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
constexpr double cutoffsPerOctave = 4.0;

double besselI0 (double x)
{
    double sum = 1, term = 1;

    for (int k = 1; term > sum * 1.0e-17; ++k)
    {
        term *= (x * x) / (4.0 * k * k);
        sum += term;
    }

    return sum;
}
}

SincTable::SincTable (int taps, int cutoffs, double kaiserBeta)
    : numTaps (taps), numCutoffs (cutoffs),
      weights ((std::size_t) taps * (numPhases + 1) * (std::size_t) cutoffs)
{
    const double halfWidth = numTaps / 2;
    auto* kernel = weights.data();

    for (int c = 0; c < numCutoffs; ++c)
    {
        const double cutoff = std::exp2 (-c / cutoffsPerOctave);

        for (int phase = 0; phase <= numPhases; ++phase, kernel += numTaps)
        {
            double sum = 0;
            double exact[maxTaps];

            for (int i = 0; i < numTaps; ++i)
            {
                const double x = i - (halfWidth - 1) - (double) phase / numPhases;
                const double edge = std::max (0.0, 1.0 - (x / halfWidth) * (x / halfWidth));
                const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * cutoff * x) / (pi * cutoff * x);
                exact[i] = sinc * besselI0 (kaiserBeta * std::sqrt (edge));
                sum += exact[i];
            }

            for (int i = 0; i < numTaps; ++i)
            {
                // sin (pi n) isn't exactly zero, and whole-sample reads must not colour the sound.
                const double w = exact[i] / sum;
                kernel[i] = std::abs (w) < 1.0e-12 ? 0.0f : (float) w;
            }
        }
    }
}

int SincTable::cutoffFor (double speed) const
{
    // A few percent over normal speed only folds what is already above 20 kHz.
    const double magnitude = std::abs (speed);
    return magnitude < 1.03 ? 0 : std::min (numCutoffs - 1, (int) std::ceil (std::log2 (magnitude) * cutoffsPerOctave));
}

const SincTable& SincTable::taps32()    { static const SincTable table (32, 9, 9.0); return table; }
const SincTable& SincTable::taps16()    { static const SincTable table (16, 9, 7.0); return table; }
const SincTable& SincTable::taps8()     { static const SincTable table (8, 1, 5.0);  return table; }
}
