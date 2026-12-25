#include "LowAlignment.h"
#include "dsp/core/Math.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
void LowSignal::prepare (double sampleRate)
{
    // The two together are a Butterworth filter of the fourth order.
    firstShape = Svf::Coefficients::lowPass (highest, 0.541196, sampleRate);
    secondShape = Svf::Coefficients::lowPass (highest, 1.306563, sampleRate);
    first.reset();
    second.reset();
    every = std::max (1, (int) (sampleRate / 4000.0));
    keptRate = sampleRate / every;
    untilNext = 0;
    kept.clear();
}

void LowSignal::process (const float* left, const float* right, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const auto low = second.process (first.process (0.5 * ((double) left[i] + right[i]), firstShape), secondShape);
        if (--untilNext > 0) continue;
        kept.push_back ((float) low);
        untilNext = every;
    }
}

namespace
{
/** Loud enough to matter beside the loudest there is, for each frame. */
std::vector<bool> whereItPlays (const std::vector<float>& samples, std::size_t frame)
{
    constexpr float enough = 0.0032f;                   // -25 dB, as energy
    std::vector<float> energies;
    for (std::size_t start = 0; start + frame <= samples.size(); start += frame)
    {
        float sum = 0;
        for (std::size_t i = 0; i < frame; ++i) sum += samples[start + i] * samples[start + i];
        energies.push_back (sum);
    }

    const float least = energies.empty() ? 0.0f : enough * *std::ranges::max_element (energies);
    std::vector<bool> plays (energies.size());
    for (std::size_t i = 0; i < energies.size(); ++i) plays[i] = energies[i] > 1.0e-9f && energies[i] >= least;
    return plays;
}
}

LowAlignment alignmentOf (const LowSignal& one, const LowSignal& other, float gainOfOne, float gainOfOther)
{
    LowAlignment result;
    const auto &a = one.samples(), &b = other.samples();
    const auto rate = one.rate();
    if (rate != other.rate()) return result;

    const auto frame = (std::size_t) (0.025 * rate);
    const int farthest = (int) (LowAlignment::farthest * 0.001 * rate);
    const auto playsA = whereItPlays (a, frame), playsB = whereItPlays (b, frame);
    std::vector<double> cross ((std::size_t) (2 * farthest + 1));
    double energyA = 0, energyB = 0;

    for (std::size_t f = 0; f < std::min (playsA.size(), playsB.size()); ++f)
    {
        if (! playsA[f] || ! playsB[f]) continue;
        const auto start = (std::ptrdiff_t) (f * frame), end = start + (std::ptrdiff_t) frame;
        if (start < farthest || end + farthest > (std::ptrdiff_t) std::min (a.size(), b.size())) continue;
        result.seconds += (double) frame / rate;
        for (auto i = start; i < end; ++i) { energyA += (double) a[(std::size_t) i] * a[(std::size_t) i]; energyB += (double) b[(std::size_t) i] * b[(std::size_t) i]; }
        for (int d = -farthest; d <= farthest; ++d)
        {
            double sum = 0;
            for (auto i = start; i < end; ++i) sum += (double) a[(std::size_t) i] * b[(std::size_t) (i - d)];
            cross[(std::size_t) (d + farthest)] += sum;
        }
    }

    if (result.seconds <= 0) return result;
    const double gain = (double) gainOfOne * gainOfOther, total = energyA * gainOfOne * gainOfOne + energyB * gainOfOther * gainOfOther;
    if (total <= 0) return result;
    const auto levelFor = [&] (double sum) { return (float) (10.0 * std::log10 (std::max (1.0e-4, 1.0 + 2.0 * gain * sum / total))); };
    const auto best = std::ranges::max_element (cross) - cross.begin();
    result.now = levelFor (cross[(std::size_t) farthest]);
    result.flipped = levelFor (-cross[(std::size_t) farthest]);
    result.best = levelFor (cross[(std::size_t) best]);
    result.delay = (float) (1000.0 * (double) (best - farthest) / rate);
    return result;
}
}
