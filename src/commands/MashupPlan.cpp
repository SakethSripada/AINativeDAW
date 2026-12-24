#include "MashupPlan.h"
#include <cmath>

namespace daw::commands
{
namespace
{
constexpr double slowest = 65, fastest = 185;           // tempos that a mix is counted in

/** From one tempo to another, counting one of them twice or half as fast if that is closer. */
double speedTo (double from, double to)
{
    const double octaves = std::log2 (to / from);
    return std::exp2 (octaves - juce::jlimit (-1.0, 1.0, std::round (octaves)));
}

/** Two songs moved by three semitones each suffer less than one moved by six. */
double costOfPitch (int semitones)
{
    const int by = std::abs (semitones);
    return by + std::max (0, by - 3);
}
}

MashupPlan planMashup (const std::vector<MashupPart>& parts, std::optional<double> tempo, std::optional<MusicalKey> key)
{
    MashupPlan plan { tempo.value_or (0), key, {} };

    if (! tempo)
    {
        // The least change in all is at the tempo of one of them, which then plays as it is.
        double least = 1.0e9;
        for (auto& candidate : parts)
        {
            if (candidate.tempo <= 0) continue;
            double count = candidate.tempo;
            while (count < slowest) count *= 2;
            while (count > fastest) count /= 2;

            double cost = 0;
            for (auto& p : parts) if (p.tempo > 0) cost += std::abs (std::log2 (speedTo (p.tempo, count)));
            if (cost < least - 1.0e-9) { least = cost; plan.tempo = count; }
        }
    }

    if (! key)
    {
        double least = 1.0e9;
        const auto first = std::ranges::find_if (parts, [] (auto& p) { return p.key.has_value(); });

        // Beginning with the key of the first, which stays when others are as good.
        if (first != parts.end())
            for (int away = 0; away < 12; ++away)
            {
                auto candidate = *first->key;
                candidate.root = (candidate.root + away) % 12;
                double cost = 0;
                for (auto& p : parts) if (p.key) cost += costOfPitch (semitonesToFit (*p.key, candidate));
                if (cost < least - 1.0e-9) { least = cost; plan.key = candidate; }
            }
    }

    for (auto& p : parts)
        plan.changes.push_back ({ p.tempo > 0 && plan.tempo > 0 ? speedTo (p.tempo, plan.tempo) : 1.0, p.key && plan.key ? semitonesToFit (*p.key, *plan.key) : 0 });

    return plan;
}
}
