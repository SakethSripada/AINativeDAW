#include "SpectralEnvelope.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
constexpr double lowestVoice = 65, highestVoice = 900;  // Hz
constexpr double spacingWithoutNote = 400;              // Hz
}

SpectralEnvelope::SpectralEnvelope (std::span<const float> window, double rate)
    : size ((int) window.size()), sampleRate (rate), fft (size), similarity (window.size()), spectrum (window.size()), curve (window.size() / 2 + 1)
{
    std::copy (window.begin(), window.end(), similarity.begin());
    fft.forward (similarity.data(), spectrum.data());
    std::vector<float> magnitudes (curve.size());
    magnitudes.front() = std::abs (spectrum[0]);
    magnitudes.back() = std::abs (spectrum[1]);
    for (std::size_t b = 1; b + 1 < magnitudes.size(); ++b) magnitudes[b] = std::hypot (spectrum[2 * b], spectrum[2 * b + 1]);
    measureSimilarity (magnitudes);
    similarityOfWindow.assign (similarity.begin(), similarity.end());
}

void SpectralEnvelope::measureSimilarity (std::span<const float> magnitudes)
{
    std::fill (spectrum.begin(), spectrum.end(), 0.0f);
    spectrum[0] = magnitudes.front() * magnitudes.front();
    spectrum[1] = magnitudes.back() * magnitudes.back();
    for (std::size_t b = 1; b + 1 < magnitudes.size(); ++b) spectrum[2 * b] = magnitudes[b] * magnitudes[b];
    fft.inverse (spectrum.data(), similarity.data());
}

int SpectralEnvelope::findPeriod() const
{
    constexpr float clear = 0.5f, asGood = 0.9f;
    const int shortest = (int) (sampleRate / highestVoice), longest = std::min (size / 2 - 1, (int) (sampleRate / lowestVoice));
    if (similarity[0] <= 0) return 0;

    // What a window takes from a longer distance is given back.
    const auto like = [&] (int lag) { return similarity[(std::size_t) lag] / similarity[0] * similarityOfWindow[0] / similarityOfWindow[(std::size_t) lag]; };
    const auto isPeak = [&] (int lag) { return like (lag) > like (lag - 1) && like (lag) >= like (lag + 1); };
    float best = clear;
    for (int lag = shortest; lag < longest; ++lag)
        if (isPeak (lag)) best = std::max (best, like (lag));

    // Two periods are as much alike as one.
    for (int lag = shortest; lag < longest; ++lag)
        if (isPeak (lag) && like (lag) >= best * asGood) return lag;

    return 0;
}

void SpectralEnvelope::measure (std::span<const float> magnitudes)
{
    measureSimilarity (magnitudes);
    const int period = findPeriod(), last = size / 2;
    const double spacing = period > 0 ? (double) size / period : spacingWithoutNote * size / sampleRate;

    float loudest = 1.0e-9f;
    for (float m : magnitudes) loudest = std::max (loudest, m);
    const float floor = std::log (loudest * 1.0e-5f);

    int knownTo = 0;
    float known = floor;

    for (int partial = 1; knownTo < last; ++partial)
    {
        // The highest place around where the partial should be.
        const int from = std::max (1, (int) std::ceil ((partial - 0.5) * spacing)), to = std::min (last, (int) std::ceil ((partial + 0.5) * spacing));
        if (from >= to) break;
        const auto top = std::max_element (magnitudes.begin() + from, magnitudes.begin() + to);
        const int place = (int) (top - magnitudes.begin());
        const float level = std::max (floor, std::log (std::max (*top, 1.0e-12f)));
        if (partial == 1) known = level;                // there is nothing to go by below the first

        for (int b = knownTo; b <= place; ++b)
            curve[(std::size_t) b] = known + (level - known) * (float) (b - knownTo) / (float) std::max (1, place - knownTo);

        knownTo = place;
        known = level;
    }

    for (int b = knownTo; b <= last; ++b) curve[(std::size_t) b] = known;
}

float SpectralEnvelope::at (double bin) const
{
    const double limited = std::clamp (bin, 0.0, size / 2 - 1.0);
    const auto i = (std::size_t) limited;
    return curve[i] + (float) (limited - (double) i) * (curve[i + 1] - curve[i]);
}
}
