#pragma once

#include "dsp/core/Math.h"
#include "dsp/stretch/Stretch.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::dsp::test
{
/** Audio in memory. */
struct InMemory final : Recording
{
    std::vector<std::vector<float>> audio;

    InMemory (std::vector<std::vector<float>> a, double rate) : Recording ((int) a.size(), (std::int64_t) a[0].size(), rate), audio (std::move (a)) {}

    void read (std::int64_t start, int count, float* const* destination) override
    {
        for (int c = 0; c < channels(); ++c)
            for (int i = 0; i < count; ++i)
                destination[c][i] = start + i >= 0 && start + i < frames() ? audio[(std::size_t) c][(std::size_t) (start + i)] : 0.0f;
    }
};

struct Change { double longer = 1, semitones = 0; };

inline std::vector<std::vector<float>> stretched (std::vector<std::vector<float>> audio, double rate, Material material, Change change, std::vector<double> attacks = {})
{
    InMemory recording (std::move (audio), rate);
    StretchSettings settings { material, TimeMap { { { 0, 0 }, { change.longer, 1 } } }, std::llround ((double) recording.frames() * change.longer), change.semitones, std::move (attacks) };
    std::vector<std::vector<float>> result ((std::size_t) recording.channels());
    CHECK (stretch (recording, settings, [&] (const float* const* channels, int count)
    {
        for (std::size_t c = 0; c < result.size(); ++c) result[c].insert (result[c].end(), channels[c], channels[c] + count);
        return true;
    }));
    CHECK ((std::int64_t) result[0].size() == settings.frames);
    return result;
}

inline double energy (const std::vector<float>& x, double from, double to)
{
    double sum = 1.0e-12;
    for (auto i = (std::size_t) std::max (0.0, from); i < std::min (x.size(), (std::size_t) std::max (0.0, to)); ++i) sum += x[i] * x[i];
    return sum;
}

inline double levelDb (const std::vector<float>& x)      { return 10.0 * std::log10 (energy (x, 0, (double) x.size()) / (double) x.size()); }
}
