#pragma once

#include "dsp/spectral/Fft.h"
#include <bit>
#include <vector>

namespace daw::dsp::test
{
/** The spectrum of a steady tone, seen through a window whose side lobes lie below -140 dB, so
    the pitch needn't line up with the transform. */
class Spectrum
{
public:
    Spectrum (const std::vector<float>& audio, double sampleRate, std::size_t start = 0) : rate (sampleRate)
    {
        const std::size_t size = std::bit_floor (audio.size() - start);
        std::vector<std::complex<double>> bins (size);
        double sum = 0, power = 0;

        for (std::size_t i = 0; i < size; ++i)
        {
            const double x = 2.0 * (double) i / (double) size - 1.0;
            const double window = besselI0 (shape * std::sqrt (std::max (0.0, 1.0 - x * x)));
            bins[i] = window * (double) audio[start + i];
            sum += window;
            power += window * window;
        }

        spreadOfTone = (double) size * power / (sum * sum);
        Fft (size).forward (bins);
        levels.resize (size / 2);

        for (std::size_t i = 0; i < levels.size(); ++i)
            levels[i] = 2.0 * std::abs (bins[i]) / sum;
    }

    /** Amplitude in dB of a tone at a frequency. Adds up the tone's whole main lobe, so it
        doesn't matter where between two bins the tone falls. */
    double levelDb (double hz) const
    {
        double sum = 1.0e-24;
        const auto centre = (long) std::lround (hz / binHz());

        for (long i = std::max (0L, centre - lobe); i <= std::min ((long) levels.size() - 1, centre + lobe); ++i)
            sum += levels[(std::size_t) i] * levels[(std::size_t) i];

        return 10.0 * std::log10 (sum / spreadOfTone);
    }

    /** The loudest thing in dB between two frequencies that isn't a harmonic of the given one. */
    double worstSpurDb (double fundamentalHz, double fromHz, double toHz) const
    {
        double peak = 1.0e-12;

        for (auto i = (std::size_t) (fromHz / binHz()); i < std::min (levels.size(), (std::size_t) (toHz / binHz())); ++i)
        {
            const double hz = (double) i * binHz();
            const double nearest = std::max (1.0, std::round (hz / fundamentalHz)) * fundamentalHz;

            if (std::abs (hz - nearest) > (double) lobe * binHz())
                peak = std::max (peak, levels[i]);
        }

        return 20.0 * std::log10 (peak);
    }

private:
    static constexpr double shape = 17;
    static constexpr long lobe = 7;

    static double besselI0 (double x)
    {
        double sum = 1, term = 1;

        for (int k = 1; term > 1.0e-12 * sum; ++k)
        {
            term *= (x / 2 / k) * (x / 2 / k);
            sum += term;
        }

        return sum;
    }

    double binHz() const        { return rate / (double) (2 * levels.size()); }

    double rate, spreadOfTone = 1;
    std::vector<double> levels;
};
}
