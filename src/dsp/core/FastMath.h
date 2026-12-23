#pragma once

#include "dsp/core/Double2.h"
#include <bit>
#include <cmath>
#include <cstdint>

/** Approximations for values that change every sample. The polynomials are minimax fits. */
namespace daw::dsp
{
/** tan (pi x) for x from 0 up to 0.4999, with a relative error below 2e-9. */
inline double fastTanPi (double x)
{
    const double xx = x * x;
    const double p = 3.141592657056098 + xx * (-2.2309460049901424 + xx * (-0.5390350700458361
                   + xx * (-0.21124222139992638 + xx * (-0.08495785577966072 + xx * -0.056161528868269556))));
    return x * p / (1.0 - 4.0 * xx);
}

/** 2 to the power x for x between -1000 and 1000, with a relative error below 1e-7. */
inline double fastExp2 (double x)
{
    const double whole = std::floor (x), f = x - whole;
    const double p = 0.9999999252990599 + f * (0.6931530692329417 + f * (0.24015363434172676
                   + f * (0.05582629156135432 + f * (0.008989351990342578 + f * 0.0018775781222774475))));
    return p * std::bit_cast<double> ((std::uint64_t) ((std::int64_t) whole + 1023) << 52);
}

/** A hyperbolic tangent as numerator and denominator, for callers that can save a division. */
struct TanhFraction
{
    Double2 above, below;
};

inline TanhFraction fastTanhFraction (Double2 x)
{
    x = max (Double2 (-4.97), min (Double2 (4.97), x));
    const Double2 xx = x * x, xxxx = xx * xx;
    return { x * ((Double2 (135135.0) + xx * 17325.0) + xxxx * (Double2 (378.0) + xx)),
             (Double2 (135135.0) + xx * 62370.0) + xxxx * (Double2 (3150.0) + xx * 28.0) };
}

/** Within 1e-4 everywhere, and much closer below 3. */
inline Double2 fastTanh (Double2 x)
{
    const auto [above, below] = fastTanhFraction (x);
    return above / below;
}
}
