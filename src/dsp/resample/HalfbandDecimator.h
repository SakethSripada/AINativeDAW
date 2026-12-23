#pragma once

#include "dsp/core/Math.h"
#include <array>

namespace daw::dsp
{
/** Halves the sample rate with two parallel chains of all-pass sections, a design that delays
    the sound by only a few samples. Coefficients follow the standard elliptic half-band
    formulas (Valenzuela and Constantinides, 1983). */
template <int numCoefficients>
class HalfbandDecimator
{
public:
    /** Everything above (output rate - passbandHz) is removed. */
    void prepare (double outputRate, double passbandHz)
    {
        const double transition = std::max (0.01, 0.5 - passbandHz / outputRate);
        double k = std::tan ((1.0 - 2.0 * transition) * pi / 4.0);
        k *= k;
        const double root = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        constexpr int order = 2 * numCoefficients + 1;

        for (int index = 0; index < numCoefficients; ++index)
        {
            const double angle = (index + 1) * pi / order;
            double numerator = 0, denominator = 0.5;

            for (int i = 0; i < 12; ++i)
            {
                const double sign = i % 2 == 0 ? 1.0 : -1.0;
                numerator += sign * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * angle);
                denominator -= sign * std::pow (q, (i + 1) * (i + 1)) * std::cos (2 * (i + 1) * angle);
            }

            const double w = std::pow (q, 0.25) * numerator / denominator, w2 = w * w;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            coefficients[(std::size_t) index] = (1.0 - x) / (1.0 + x);
        }

        reset();
    }

    void reset()                        { x1 = {}; y1 = {}; }

    /** Takes two samples at the high rate, earlier first, and returns one at the low rate. */
    float process (float first, float second)
    {
        double paths[2] { second, first };

        for (std::size_t i = 0; i < (std::size_t) numCoefficients; ++i)
        {
            double& x = paths[i % 2];
            const double y = x1[i] + coefficients[i] * (x - y1[i]);
            x1[i] = x;
            y1[i] = y;
            x = y;
        }

        return (float) (0.5 * (paths[0] + paths[1]));
    }

    /** The delay of low frequencies, in samples at the low rate. */
    double latency() const
    {
        double sections[2] {};

        for (std::size_t i = 0; i < (std::size_t) numCoefficients; ++i)
            sections[i % 2] += (1.0 - coefficients[i]) / (1.0 + coefficients[i]);

        // The second path's input is half an output sample older. Output time is that of `first`.
        return 0.5 * (sections[0] + sections[1] + 0.5) - 0.5;
    }

private:
    std::array<double, (std::size_t) numCoefficients> coefficients {}, x1 {}, y1 {};
};
}
