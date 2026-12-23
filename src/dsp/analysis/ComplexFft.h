#pragma once

#include "dsp/core/Math.h"
#include <bit>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace daw::dsp
{
/** A power-of-two complex FFT for offline analysis, in float or double. Real and imaginary
    parts are separate arrays, which lets the compiler vectorise it. */
template <typename Float>
class ComplexFft
{
public:
    explicit ComplexFft (std::size_t length) : size (std::bit_ceil (length)), reversed (size)
    {
        for (std::size_t i = 1; i < size; ++i)
            reversed[i] = (reversed[i / 2] / 2) | ((i & 1) != 0 ? size / 2 : 0);

        // Each stage has its own factors in a row: one for the first, two for the second and so on.
        for (std::size_t half = 1; half < size; half *= 2)
            for (std::size_t i = 0; i < half; ++i)
            {
                cosines.push_back ((Float) std::cos (pi * (double) i / (double) half));
                sines.push_back ((Float) -std::sin (pi * (double) i / (double) half));
            }
    }

    std::size_t length() const      { return size; }

    /** In place, without scaling. */
    void forward (std::span<Float> real, std::span<Float> imaginary) const
    {
        for (std::size_t i = 0; i < size; ++i)
            if (i < reversed[i])
            {
                std::swap (real[i], real[reversed[i]]);
                std::swap (imaginary[i], imaginary[reversed[i]]);
            }

        for (std::size_t half = 1; half < size; half *= 2)
            for (std::size_t start = 0; start < size; start += half * 2)
                combine (real.data() + start, imaginary.data() + start, half);
    }

private:
    void combine (Float* real, Float* imaginary, std::size_t half) const
    {
        const Float* c = cosines.data() + half - 1;
        const Float* s = sines.data() + half - 1;
        Float* upperReal = real + half;
        Float* upperImaginary = imaginary + half;

        for (std::size_t i = 0; i < half; ++i)
        {
            const Float re = c[i] * upperReal[i] - s[i] * upperImaginary[i];
            const Float im = c[i] * upperImaginary[i] + s[i] * upperReal[i];
            upperReal[i] = real[i] - re;
            upperImaginary[i] = imaginary[i] - im;
            real[i] += re;
            imaginary[i] += im;
        }
    }

    std::size_t size;
    std::vector<std::size_t> reversed;
    std::vector<Float> cosines, sines;
};
}
