#include "ToneStack.h"
#include "dsp/core/Math.h"
#include <complex>

namespace daw::dsp::amp
{
ToneStack::Analog ToneStack::analogFor (const ToneParts& p, double t, double m, double bassKnob)
{
    const double l = std::exp (3.4 * (bassKnob - 1)) * std::min (1.0, bassKnob * 20);
    const double r1 = p.treble, r2 = p.bass, r3 = p.middle, r4 = p.slope, c1 = p.trebleCap, c2 = p.bassCap, c3 = p.middleCap, all = c1 * c2 * c3;
    const double r33 = r3 * r3, mm = m * m;

    // What the squares of the middle knob multiply is the same above and below the line.
    const double square2 = (c1 * c3 + c2 * c3) * r33, square3 = all * (r1 * r33 + r33 * r4);

    Analog h;
    h.above[1] = t * c1 * r1 + m * c3 * r3 + l * (c1 * r2 + c2 * r2) + c1 * r3 + c2 * r3;
    h.above[2] = t * (c1 * c2 * r1 * r4 + c1 * c3 * r1 * r4) - mm * square2 + m * (c1 * c3 * r1 * r3 + square2)
               + l * (c1 * c2 * r1 * r2 + c1 * c2 * r2 * r4 + c1 * c3 * r2 * r4) + l * m * (c1 * c3 * r2 * r3 + c2 * c3 * r2 * r3)
               + c1 * c2 * r1 * r3 + c1 * c2 * r3 * r4 + c1 * c3 * r3 * r4;
    h.above[3] = l * m * all * (r1 * r2 * r3 + r2 * r3 * r4) + (m - mm) * square3 + (t - t * m) * all * r1 * r3 * r4 + t * l * all * r1 * r2 * r4;

    h.below[1] = c1 * r1 + c1 * r3 + c2 * r3 + c2 * r4 + c3 * r4 + m * c3 * r3 + l * (c1 * r2 + c2 * r2);
    h.below[2] = m * (c1 * c3 * r1 * r3 - c2 * c3 * r3 * r4 + square2) + l * m * (c1 * c3 * r2 * r3 + c2 * c3 * r2 * r3) - mm * square2
               + l * (c1 * c2 * r2 * r4 + c1 * c2 * r1 * r2 + c1 * c3 * r2 * r4 + c2 * c3 * r2 * r4)
               + c1 * c2 * r1 * r4 + c1 * c3 * r1 * r4 + c1 * c2 * r3 * r4 + c1 * c2 * r1 * r3 + c1 * c3 * r3 * r4 + c2 * c3 * r3 * r4;
    h.below[3] = l * m * all * (r1 * r2 * r3 + r2 * r3 * r4) + (m - mm) * square3 - m * all * r1 * r3 * r4 + l * all * r1 * r2 * r4 + all * r1 * r3 * r4;
    return h;
}

double ToneStack::gainDb (const Analog& h, double hz)
{
    const std::complex<double> s (0, twoPi * hz);
    const auto at = [&] (const std::array<double, 4>& c) { return c[0] + s * (c[1] + s * (c[2] + s * c[3])); };
    return 20 * std::log10 (std::max (1.0e-9, std::abs (at (h.above) / at (h.below))));
}

void ToneStack::set (const Analog& h, double sampleRate)
{
    // s = k (1 - z) / (1 + z), where z is a delay of one sample.
    const double k = 2 * sampleRate;
    const auto digital = [k] (const std::array<double, 4>& c)
    {
        const double c0 = c[0], c1 = c[1] * k, c2 = c[2] * k * k, c3 = c[3] * k * k * k;
        return std::array { c0 + c1 + c2 + c3, 3 * c0 + c1 - c2 - 3 * c3, 3 * c0 - c1 - c2 + 3 * c3, c0 - c1 + c2 - c3 };
    };

    b = digital (h.above);
    a = digital (h.below);
    const double scale = 1 / a[0];
    for (auto& x : b) x *= scale;
    for (auto& x : a) x *= scale;
}
}
