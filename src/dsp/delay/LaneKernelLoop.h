#pragma once

#include "dsp/core/Simd.h"
#include "dsp/delay/LaneKernel.h"

/** Compiled once per instruction set. Include this only from the kernel's own source files, and don't use
    standard library functions here: an inline one compiled for AVX2 could end up in the baseline build. */
namespace daw::dsp::lanes::inline DAW_SIMD_NAMESPACE
{
inline void rotate (LaneBlock& block, int count, float tangent)
{
    auto* data = reinterpret_cast<float*> (&block);
    const Float8 t (tangent);

    for (int distance = 1; distance < (int) numLanes; distance *= 2)
        for (int i = 0; i < (int) numLanes; ++i)
        {
            if ((i & distance) != 0) continue;
            float* a = data + i * gridSize;
            float* b = a + distance * gridSize;

            for (int n = 0; n < count; n += 8)
            {
                const Float8 x = Float8::load (a + n), y = Float8::load (b + n);
                mulAdd (t, y, x).store (a + n);
                (t * x - y).store (b + n);
            }
        }
}

inline void crossfade (float* destination, const float* from, const float* to, float gain, float weight, float weightStep, int count)
{
    const Float8 lanes ({ 0.0f, 1.0f, 2.0f, 3.0f }, { 4.0f, 5.0f, 6.0f, 7.0f });

    for (int n = 0; n < count; n += 8)
    {
        const Float8 a = Float8::load (from + n), share = mulAdd (lanes + Float8 ((float) n), Float8 (weightStep), Float8 (weight));
        (Float8 (gain) * mulAdd (share, Float8::load (to + n) - a, a)).store (destination + n);
    }
}

inline void interpolate (float* destination, const SincDelayLine::Place* places, int count)
{
    constexpr int numTaps = SincDelayLine::numTaps;

    for (int n = 0; n < count; ++n)
    {
        const auto& p = places[n];
        const Float8 blend (p.blend);
        Float8 sum (0.0f);

        for (int i = 0; i < numTaps; i += 8)
        {
            const Float8 here = Float8::load (p.weights + i);
            sum = mulAdd (Float8::load (p.samples + i), mulAdd (Float8::load (p.weights + numTaps + i) - here, blend, here), sum);
        }

        alignas (16) float parts[4];
        (sum.low() + sum.high()).store (parts);
        destination[n] = (parts[0] + parts[1]) + (parts[2] + parts[3]);
    }
}
}
