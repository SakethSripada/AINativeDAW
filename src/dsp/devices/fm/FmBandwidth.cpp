#include "dsp/devices/fm/FmSound.h"
#include "dsp/core/Math.h"

namespace daw::dsp::fm
{
namespace
{
/** How far the sidebands reach that are louder than -80 dB. When a sine turns the phase of another by some
    radians, there are radians + 4.3 * radians ^ 0.4 of them to a side. The two parts are kept apart, because
    a weaker modulation then needs one power for all that modulate together. */
struct Reach
{
    static double root (double x)               { return std::pow (x, sidebandPower); }

    double straight = 0, bent = 0;

    void add (double radians, double rootOfRadians, double hz)
    {
        // Next to nothing has no sidebands.
        straight += hz * (radians < 1.0e-3 ? radians * 1000.0 : radians);
        bent += radians < 1.0e-3 ? 0.0 : hz * 4.3 * rootOfRadians;
    }

    double at (double share, double rootOfShare) const      { return straight * share + bent * rootOfShare; }
};

/** The strongest feedback, in cycles, whose overtones are gone before they reach the limit. */
double cleanFeedback (double harmonicsBelowLimit)
{
    const double n = std::max (2.0, harmonicsBelowLimit);
    const double needed = std::max (0.25, 8.0 - 1.3333 * std::log (n));
    return std::max (0.05, 1.0 - std::pow (1.06 * needed / n, 0.6667)) / twoPi;
}
}

/** What is only heard may reach up to where it folds back below 20 kHz. What modulates others has to stay
    below half the sample rate, because they would bring down what has folded back anywhere. */
double FmSound::limitFor (const VoiceContext& c, int index) const
{
    for (std::size_t to = 0; to < inputs.size(); ++to)
        if ((inputs[to] & (1u << index)) != 0) return 0.5 * c.voiceRate();

    return c.harmonicLimitHz;
}

FmSound::Bandwidths FmSound::limitModulation (const VoiceContext& c, bool isFirst)
{
    // How fast the phase of each operator runs at most, and how far up its spectrum reaches.
    std::array<double, numOperators> speeds, widths, depths;
    std::array<int, numOperators> waveOf, levels;
    std::array<std::array<double, numOperators>, numOperators> roots {};         // of how deep each connection is

    for (std::size_t i = 0; i < speeds.size(); ++i)
    {
        speeds[i] = widths[i] = std::abs (operators[i].hz);
        waveOf[i] = shared.operators[i].wave;
        levels[i] = Wavetable::levelFor (speeds[i], limitFor (c, (int) i));

        for (std::size_t by = 0; by < speeds.size(); ++by)
            if (by != i && modulation[i][by].target > 0.0f) roots[i][by] = Reach::root (twoPi * (double) (modulation[i][by].target * peakOf (operators[by])));
    }

    // Overtones above this are the first to go where a waveform modulates another.
    constexpr double dispensableHz = 5000;

    const auto makeDuller = [&] (std::size_t i)
    {
        const double highest = waveReach (waveOf[i], levels[i]).highest;
        if (levels[i] + 1 >= Wavetable::numLevels || highest == 1.0 || highest * speeds[i] <= dispensableHz) return false;
        ++levels[i];
        return true;
    };

    const auto visit = [&] (int index)
    {
        const auto i = (std::size_t) index;
        auto& to = modulation[i];
        const double own = std::abs (operators[i].hz);
        const double limit = limitFor (c, index), room = std::max (0.0, limit - own);
        double speed = own, reach = 0;

        for (std::size_t by = 0; by < speeds.size(); ++by)
            depths[by] = by == i ? 0.0 : twoPi * (double) (to[by].target * peakOf (operators[by]));

        const auto whole = [&]
        {
            Reach sum;
            for (std::size_t by = 0; by < speeds.size(); ++by)
            {
                if (depths[by] <= 0.0) continue;
                const auto wave = waveReach (waveOf[by], levels[by]);
                sum.add (depths[by] * wave.steepness / wave.highest, roots[i][by] * wave.rootOfSteepness, speeds[by] * wave.highest);
            }
            return sum;
        };

        double share = 1, rootOfShare = 1;
        auto parts = whole();
        reach = parts.at (1, 1);

        for (bool isDuller = true; isDuller && reach > room; parts = whole(), reach = parts.at (1, 1))
        {
            isDuller = false;
            for (std::size_t by = 0; by < speeds.size(); ++by) if (depths[by] > 0.0) isDuller = makeDuller (by) || isDuller;
        }

        // Weaker modulation has fewer sidebands, though not in proportion.
        for (int round = 0; round < 4 && reach > room; ++round)
        {
            share *= room / reach;
            rootOfShare = Reach::root (share);
            reach = parts.at (share, rootOfShare);
        }

        for (std::size_t by = 0; by < speeds.size(); ++by)
        {
            speed += depths[by] * share * speeds[by];
            if (share == 1.0 || by == i) continue;
            to[by].target *= (float) share;
            roots[i][by] *= rootOfShare;
        }

        if (auto& feedback = to[i]; feedback.target != 0.0f)
        {
            const double clean = std::min (1.0, twoPi * cleanFeedback (limit / std::max (1.0, speed))), peak = std::max (1.0, (double) peakOf (operators[i]));

            // Overtones make the wave steeper, and so it takes less until it tips over.
            const auto excess = [&] { return twoPi * (double) feedback.target * peak * waveReach (waveOf[i], levels[i]).steepness / clean; };
            if (waveOf[i] == wave::sine) feedback.target *= (float) (clean / peak);
            else
            {
                while (excess() > 1.0 && makeDuller (i)) {}
                feedback.target *= (float) std::min (1.0, 1.0 / excess());
            }
        }

        speeds[i] = speed;
        widths[i] = own + reach;
    };

    // Within a circle the first pass has nothing to go by yet, and a second one is close enough.
    for (int round = 0; round < 2; ++round)
        for (int n = 0; n < graph.numSteps; ++n)
        {
            const auto& step = graph.steps[(std::size_t) n];
            if (round > 0 && step.numMembers == 1) continue;
            for (int m = 0; m < step.numMembers; ++m) visit (step.members[(std::size_t) m]);
        }

    for (auto& row : modulation)
        for (auto& index : row)
        {
            if (isFirst) index.jump (index.target);
            else         index.step *= index.target - index.value;
        }

    // A little room on top, because levels only change back when there is some.
    std::array<double, numOperators> limits;
    for (std::size_t i = 0; i < limits.size(); ++i)
        limits[i] = std::min (limitFor (c, (int) i), 1.2 * widths[i] * (double) (Wavetable::maxHarmonics >> levels[i]));
    return { widths, limits };
}
}
