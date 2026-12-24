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

std::vector<Wavetable::Spectrum> spectra()
{
    const auto odd = [] (int h) { return h % 2 == 1 ? 1.0 : 0.0; };
    const auto listed = [] (std::initializer_list<double> levels)
    {
        return [levels = std::vector<double> (levels)] (int h) { return h <= (int) levels.size() ? levels[(std::size_t) h - 1] : 0.0; };
    };

    static_assert (waveNames.size() == 16);
    return {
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
}

struct Waves
{
    std::shared_ptr<const Wavetable> table;
    std::array<std::array<WaveReach, (std::size_t) Wavetable::numLevels>, waveNames.size()> reach {};

    Waves()
    {
        const auto frames = spectra();
        table = Wavetable::fromSpectra (frames);

        for (std::size_t w = 0; w < frames.size(); ++w)
            for (std::size_t level = 0; level < reach[w].size(); ++level)
            {
                // Their strengths add up to more than the steepest place, but not by much where it matters.
                constexpr double faint = 1.0e-3;
                double sum = 0, highest = 1;
                for (std::size_t h = 1; h < frames[w].size() && h <= (std::size_t) (Wavetable::maxHarmonics >> level); ++h)
                {
                    const double strength = 2.0 * std::abs (frames[w][h]);
                    sum += strength * (double) h;
                    if (strength * (double) h > faint) highest = (double) h;
                }
                reach[w][level] = { highest, sum, std::pow (sum / highest, sidebandPower) };
            }
    }
};

const Waves& built()
{
    static const Waves w;
    return w;
}
}

const Wavetable& waves()                        { return *built().table; }
WaveReach waveReach (int wave, int level)       { return built().reach[(std::size_t) wave][(std::size_t) level]; }
}
