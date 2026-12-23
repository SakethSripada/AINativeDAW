#pragma once

#include "dsp/core/Math.h"
#include <complex>
#include <span>
#include <vector>

namespace daw::dsp
{
/** An in-place radix-2 transform in double precision, for building tables and for tests.
    It is written for accuracy and size, not for use on the audio thread. */
class Fft
{
public:
    /** The size must be a power of two. */
    explicit Fft (std::size_t size) : twiddles (size / 2)
    {
        for (std::size_t i = 0; i < twiddles.size(); ++i)
            twiddles[i] = std::polar (1.0, -twoPi * (double) i / (double) size);
    }

    std::size_t size() const                                { return twiddles.size() * 2; }

    void forward (std::span<std::complex<double>> x) const  { run<false> (x); }

    /** Not scaled: a forward and inverse pair multiplies by size(). */
    void inverse (std::span<std::complex<double>> x) const  { run<true> (x); }

private:
    template <bool isInverse>
    void run (std::span<std::complex<double>> x) const
    {
        const std::size_t n = size();

        for (std::size_t i = 1, j = 0; i < n; ++i)
        {
            std::size_t bit = n >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;

            if (i < j)
                std::swap (x[i], x[j]);
        }

        for (std::size_t half = 1; half < n; half *= 2)
        {
            const std::size_t stride = n / (2 * half);

            for (std::size_t start = 0; start < n; start += 2 * half)
            {
                // Plain numbers rather than std::complex, whose operators the compiler
                // turns into much slower code here.
                auto* low = reinterpret_cast<double*> (x.data() + start);
                auto* high = low + 2 * half;

                for (std::size_t k = 0; k < half; ++k, low += 2, high += 2)
                {
                    const double wr = twiddles[k * stride].real();
                    const double wi = isInverse ? -twiddles[k * stride].imag() : twiddles[k * stride].imag();
                    const double tr = high[0] * wr - high[1] * wi, ti = high[0] * wi + high[1] * wr;
                    const double ar = low[0], ai = low[1];
                    low[0] = ar + tr;
                    low[1] = ai + ti;
                    high[0] = ar - tr;
                    high[1] = ai - ti;
                }
            }
        }
    }

    std::vector<std::complex<double>> twiddles;
};
}
