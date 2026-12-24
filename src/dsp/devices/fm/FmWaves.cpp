#include "dsp/devices/fm/FmWaves.h"
#include "dsp/core/Math.h"

namespace daw::dsp::fm
{
namespace
{
/** Sines at the given levels, starting with the fundamental. */
Wavetable::Spectrum partials (auto&& levelOf, int count = Wavetable::maxHarmonics - 1)
{
    Wavetable::Spectrum s ((std::size_t) count + 1);
    for (int h = 1; h <= count; ++h) s[(std::size_t) h] = { 0.0, -0.5 * levelOf (h) };
    return s;
}

/** One cycle, from its value at each phase. Corners are kept, as they come out of long tables. */
Wavetable::Spectrum drawn (double (*valueAt) (double phase))
{
    std::vector<float> cycle (4096);
    for (std::size_t i = 0; i < cycle.size(); ++i) cycle[i] = (float) valueAt ((double) i / (double) cycle.size());
    return Wavetable::analyze (cycle);
}

double sine (double phase)      { return std::sin (twoPi * phase); }

std::shared_ptr<const Wavetable> build()
{
    const auto odd = [] (int h) { return h % 2 == 1 ? 1.0 : 0.0; };
    const auto listed = [] (std::initializer_list<double> levels)
    {
        return [levels = std::vector<double> (levels)] (int h) { return h <= (int) levels.size() ? levels[(std::size_t) h - 1] : 0.0; };
    };

    const std::vector<Wavetable::Spectrum> frames
    {
        partials (listed ({ 1 })),
        drawn ([] (double p) { return p < 0.5 ? sine (p) : 0.0; }),
        drawn ([] (double p) { return std::abs (sine (p)); }),
        drawn ([] (double p) { return std::fmod (p, 0.5) < 0.25 ? std::abs (sine (p)) : 0.0; }),
        drawn ([] (double p) { return p < 0.5 ? sine (2 * p) : 0.0; }),
        partials ([=] (int h) { return odd (h) * 8.0 / (pi * pi) / (h * h) * (h % 4 == 1 ? 1 : -1); }),
        partials ([=] (int h) { return odd (h) * 1.2 / h * std::exp (-0.18 * (h - 1)); }),
        partials ([=] (int h) { return odd (h) * 4.0 / pi / h; }),
        partials ([] (int h) { return 0.75 / h * std::exp (-0.12 * (h - 1)); }),
        partials ([] (int h) { return 2.0 / pi / h; }),
        partials ([] (int h) { return 2.4 / pi / h * std::sin (pi * h * 0.125); }),
        partials (listed ({ 0.6, 0.35, 0, 0.2, 0, 0, 0, 0.1 })),
        partials (listed ({ 0.7, 0, 0.4 })),
        partials (listed ({ 0.5, 0.35, 0.35, 0.15, 0, 0.1, 0, 0.12 })),
        partials ([] (int h) { return 0.35 * std::exp (-0.5 * std::pow ((h - 5) / 1.6, 2)) + 0.5 * std::exp (-0.9 * (h - 1)); }, 24)
    };

    static_assert (waveNames.size() == 16);
    return Wavetable::fromSpectra (frames);
}
}

const Wavetable& waves()
{
    static const auto table = build();
    return *table;
}
}
