#include "AttackGuard.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
AttackGuard::AttackGuard (Recording& s, const TimeMap& m, const std::vector<double>& attacks, int r) : source (s), map (m), reach (r)
{
    constexpr double seconds = 0.006;                   // short enough to follow what rings
    history.resize ((std::size_t) std::ceil (seconds * s.sampleRate() / step));
    for (double attack : attacks) places.push_back (map.outputAt (attack));
    for (auto& channel : original) channel.resize (history.size() * step);
}

void AttackGuard::process (float* const* audio, int count)
{
    for (int done = 0; done < count; done += step)
    {
        float* const pointers[] = { audio[0] + done, source.channels() > 1 ? audio[1] + done : nullptr };
        processStep (pointers, std::min (step, count - done));
    }
}

void AttackGuard::processStep (float* const* audio, int count)
{
    float energy = 1.0e-12f;
    for (int c = 0; c < source.channels(); ++c)
        for (int i = 0; i < count; ++i) energy += audio[c][i] * audio[c][i];
    std::rotate (history.begin(), history.begin() + 1, history.end());
    history.back() = energy;

    const auto end = position + count;
    while (next < places.size() && places[next] < (double) end) ++next;
    float wanted = 1;

    if (next < places.size() && places[next] - (double) end < reach)
    {
        float* const pointers[] = { original[0].data(), original[1].data() };
        const auto length = (int) original[0].size();
        source.read (std::llround (map.inputAt ((double) end)) - length, length, pointers);

        float before = 1.0e-12f, now = 0;
        for (int c = 0; c < source.channels(); ++c)
            for (float x : original[c]) before += x * x;
        for (float e : history) now += e;
        wanted = std::min (1.0f, std::sqrt (before / now));
    }

    for (int i = 0; i < count; ++i)
    {
        const float g = gain + (wanted - gain) * (float) (i + 1) / (float) count;
        for (int c = 0; c < source.channels(); ++c) audio[c][i] *= g;
    }

    gain = wanted;
    position = end;
}
}
