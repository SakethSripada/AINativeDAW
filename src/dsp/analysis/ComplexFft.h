#pragma once

#include "dsp/core/Math.h"
#include <bit>
#include <complex>
#include <span>
#include <vector>

namespace daw::dsp
{
/** A power-of-two complex FFT for offline analysis, in float or double. */
template <typename Float>
class ComplexFft
{
public:
    using Complex = std::complex<Float>;

    explicit ComplexFft (std::size_t length) : size (std::bit_ceil (length)), twiddles (size / 2), reversed (size)
    {
        for (std::size_t i = 0; i < twiddles.size(); ++i)
            twiddles[i] = Complex (std::polar (1.0, -twoPi * (double) i / (double) size));

        for (std::size_t i = 1; i < size; ++i)
            reversed[i] = (reversed[i / 2] / 2) | ((i & 1) != 0 ? size / 2 : 0);
    }

    std::size_t length() const      { return size; }

    /** In place, without scaling. */
    void forward (std::span<Complex> x) const
    {
        for (std::size_t i = 0; i < size; ++i)
            if (i < reversed[i])
                std::swap (x[i], x[reversed[i]]);

        for (std::size_t half = 1; half < size; half *= 2)
        {
            const auto stride = size / (half * 2);

            for (std::size_t start = 0; start < size; start += half * 2)
                for (std::size_t i = 0; i < half; ++i)
                {
                    const auto w = twiddles[i * stride], a = x[start + i], b = x[start + i + half];
                    const Complex rotated (w.real() * b.real() - w.imag() * b.imag(), w.real() * b.imag() + w.imag() * b.real());
                    x[start + i] = a + rotated;
                    x[start + i + half] = a - rotated;
                }
        }
    }

private:
    std::size_t size;
    std::vector<Complex> twiddles;
    std::vector<std::size_t> reversed;
};
}
