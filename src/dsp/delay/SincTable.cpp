#include "SincTable.h"
#include "dsp/core/Kaiser.h"

namespace daw::dsp
{
namespace
{
constexpr double beta = 10.5;                           // about 104 dB of stopband
constexpr double halfWidth = SincTable::baseTaps / 2;

double windowedSinc (double x)      { return sinc (x) * kaiserWindow (x / halfWidth, beta); }
}

const SincTable& SincTable::shared()
{
    static const SincTable table;
    return table;
}

SincTable::SincTable()
{
    // One spare entry, so a lookup at the last phase can always blend with the next.
    prototype.resize ((std::size_t) (baseTaps / 2 * phases) + 2);

    for (std::size_t i = 0; i < prototype.size(); ++i)
        prototype[i] = (float) (i % phases == 0 && i != 0 ? 0.0 : windowedSinc ((double) i / phases));

    for (std::size_t step = 0; step < banks.size(); ++step)
    {
        auto& bank = banks[step];
        const double speed = std::exp2 ((double) step / stepsPerOctave);
        bank.taps = (int) std::ceil (baseTaps * speed / 4.0 - 1.0e-9) * 4;
        bank.coefficients.resize ((std::size_t) ((phases + 1) * bank.taps));
        std::array<double, maxTaps> row {};

        for (int phase = 0; phase <= phases; ++phase)
        {
            double sum = 0;

            for (int tap = 0; tap < bank.taps; ++tap)
            {
                const double distance = tap - (bank.taps / 2 - 1) - (double) phase / phases;
                const bool isZeroCrossing = step == 0 && phase % phases == 0 && distance != 0.0;
                row[(std::size_t) tap] = isZeroCrossing ? 0.0 : windowedSinc (distance / speed);
                sum += row[(std::size_t) tap];
            }

            // Equal gain at DC for every phase keeps low notes free of phase-rate ripple.
            for (int tap = 0; tap < bank.taps; ++tap)
                bank.coefficients[(std::size_t) (phase * bank.taps + tap)] = (float) (row[(std::size_t) tap] / sum);
        }
    }
}
}
