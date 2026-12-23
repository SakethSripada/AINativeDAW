#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

/** Branch-free float approximations that compilers turn into SIMD when called in a loop.
    The relative error of each is below 3e-7, close to the resolution of a float. */
namespace daw::dsp
{
/** x must be a positive, normal number. */
inline float fastLog2 (float x)
{
    // Split x into 2^exponent * mantissa with the mantissa between sqrt(1/2) and sqrt(2),
    // where the series for the inverse hyperbolic tangent converges quickly.
    constexpr std::int32_t rootHalf = 0x3f3504f3;
    const auto offset = std::bit_cast<std::int32_t> (x) - rootHalf;
    const float exponent = (float) (offset >> 23);
    const float mantissa = std::bit_cast<float> ((offset & 0x007fffff) + rootHalf);

    const float s = (mantissa - 1.0f) / (mantissa + 1.0f);
    const float s2 = s * s;
    return exponent + s * (2.88539008f + s2 * (0.96179669f + s2 * (0.57707802f + s2 * 0.41219859f)));
}

/** Saturates outside -126 to 126. */
inline float fastExp2 (float x)
{
    // Adding this number pushes the fraction out of the mantissa, which rounds to the nearest integer.
    constexpr float rounder = 12582912.0f;
    x = std::min (126.0f, std::max (-126.0f, x));
    const float shifted = x + rounder;
    const auto whole = std::bit_cast<std::int32_t> (shifted) - std::bit_cast<std::int32_t> (rounder);
    const float r = x - (shifted - rounder);

    const float fraction = 1.0f + r * (0.693147181f + r * (0.240226507f + r * (0.0555041087f
                                + r * (0.00961812911f + r * (0.00133335581f + r * 0.000154035304f)))));
    return fraction * std::bit_cast<float> ((whole + 127) << 23);
}

inline float fastExp (float x)          { return fastExp2 (x * 1.44269504f); }
inline float fastDbToGain (float db)    { return fastExp2 (db * 0.166096405f); }

/** gain must be positive and normal. */
inline float fastGainToDb (float gain)  { return 6.02059991f * fastLog2 (gain); }

/** Absolute error below 3e-7. */
inline float fastTanh (float x)
{
    const float e = fastExp (-2.0f * std::abs (x));
    return std::copysign ((1.0f - e) / (1.0f + e), x);
}

/** Absolute error below 2e-7. */
inline float fastAtan (float x)
{
    const float a = std::abs (x);
    const float z = a > 1.0f ? 1.0f / a : a;
    const float z2 = z * z;
    const float angle = z * (0.999999336f + z2 * (-0.333298606f + z2 * (0.199465638f + z2 * (-0.139086206f
                           + z2 * (0.0964217495f + z2 * (-0.0559120288f + z2 * (0.0218627563f - z2 * 0.00405451279f)))))));
    return std::copysign (a > 1.0f ? 1.57079633f - angle : angle, x);
}

/** e to the power of x in double precision, for x from -700 to 0. Relative error below 1e-12. */
inline double fastDecay (double x)
{
    constexpr double rounder = 6755399441055744.0;
    const double scaled = std::max (-1000.0, x * 1.4426950408889634);
    const double shifted = scaled + rounder;
    const double r = (scaled - (shifted - rounder)) * 0.6931471805599453;

    // The low bits of `shifted` hold the integer, so moving them up builds the power of two.
    const auto power = std::bit_cast<double> ((std::bit_cast<std::uint64_t> (shifted) + 1023) << 52);
    const double series = 1.0 + r * (1.0 + r * (1.0 / 2 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120
                              + r * (1.0 / 720 + r * (1.0 / 5040 + r * (1.0 / 40320 + r * (1.0 / 362880 + r * (1.0 / 3628800))))))))));
    return series * power;
}

/** The natural logarithm of cosh x, the integral of tanh. Absolute error below 1e-12. */
inline double fastLogCosh (double x)
{
    // log (cosh x) = |x| + log (1 + e^-2|x|) - log 2. The logarithm's argument is between 1
    // and 2, so a series around the square root of 2 covers it.
    constexpr double root = 1.4142135623730951, halfLog2 = 0.34657359027997264;
    const double a = std::abs (x), m = 1.0 + fastDecay (-2.0 * a);
    const double s = (m - root) / (m + root), s2 = s * s;
    const double series = 1.0 + s2 * (1.0 / 3 + s2 * (1.0 / 5 + s2 * (1.0 / 7 + s2 * (1.0 / 9
                              + s2 * (1.0 / 11 + s2 * (1.0 / 13 + s2 * (1.0 / 15)))))));
    return a + 2.0 * s * series - halfLog2;
}
}
