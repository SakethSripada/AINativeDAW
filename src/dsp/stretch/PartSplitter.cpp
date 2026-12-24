#include "PartSplitter.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
namespace
{
/** Puts the smaller of each pair into the first row. */
void order (float* a, float* b, int count)
{
    for (int i = 0; i < count; ++i)
    {
        const float low = std::min (a[i], b[i]), high = std::max (a[i], b[i]);
        a[i] = low;
        b[i] = high;
    }
}

/** The median of an odd number of rows, place by place. Of a little more than half of them the smallest and
    the largest can't be it, so they go and the next row comes in, until one is left. */
template <class RowAt>
void medianOfRows (int rows, int count, std::vector<float>& work, float* result, RowAt&& rowAt)
{
    int kept = rows / 2 + 2;
    work.resize ((std::size_t) (kept * count));
    const auto row = [&] (int i) { return work.data() + i * count; };
    for (int i = 0; i < kept; ++i) std::copy_n (rowAt (i), count, row (i));

    for (int next = kept; ; ++next)
    {
        for (int i = 1; i < kept; ++i)     order (row (0), row (i), count);                 // the smallest to the front
        for (int i = 1; i < kept - 1; ++i) order (row (i), row (kept - 1), count);         // the largest to the end
        if (next >= rows) break;
        --kept;
        std::copy_n (rowAt (next), count, row (0));
    }

    std::copy_n (row (1), count, result);
}

/** Where a bin has its numbers. DC and the highest frequency share the first pair, as they are real. */
std::pair<std::size_t, std::size_t> placesOf (int bin, int bins)
{
    if (bin == 0) return { 0, 0 };
    if (bin == bins - 1) return { 1, 1 };
    return { (std::size_t) (2 * bin), (std::size_t) (2 * bin + 1) };
}
}

void PartSplitter::take (const Frames& frames, int frame, Spectrum* first)
{
    constexpr int side = acrossPitch / 2;
    steady.resize ((std::size_t) bins);
    wide.resize ((std::size_t) bins);

    // The spectrum goes on beyond its ends with the last value.
    const auto* level = frames.levelsOf (frame, bins);
    padded.resize ((std::size_t) (bins + 2 * side));
    std::fill_n (padded.begin(), side, level[0]);
    std::copy_n (level, bins, padded.begin() + side);
    std::fill_n (padded.end() - side, side, level[bins - 1]);

    medianOfRows (alongTime, bins, work, steady.data(), [&] (int i) { return frames.levelsOf (frame + i - alongTime / 2, bins); });
    medianOfRows (acrossPitch, bins, work, wide.data(), [&] (int i) { return padded.data() + i; });

    for (int b = 0; b < bins; ++b)
    {
        const float s = steady[(std::size_t) b], w = wide[(std::size_t) b], both = s * s + w * w;
        const float share = both > 1.0e-20f ? s * s / both : 0.5f;

        const auto [re, im] = placesOf (b, bins);
        for (int c = 0; c < channels; ++c)
        {
            const auto& spectrum = frames.spectra[c][(std::size_t) frame];
            first[c][re] = spectrum[re] * share;
            first[c][im] = spectrum[im] * share;
        }
    }
}

void CenterSplitter::take (const Frames& frames, int frame, Spectrum* first)
{
    for (int b = 0; b < bins; ++b)
    {
        const auto [re, im] = placesOf (b, bins);

        // How much of it is the same on both sides, over three frames so that it doesn't flutter.
        float same = 0, all = 1.0e-20f;
        for (int f = frame - 1; f <= frame + 1; ++f)
        {
            const auto& left = frames.spectra[0][(std::size_t) f];
            const auto& right = frames.spectra[1][(std::size_t) f];
            same += 2 * (left[re] * right[re] + left[im] * right[im]);
            all += left[re] * left[re] + left[im] * left[im] + right[re] * right[re] + right[im] * right[im];
        }

        const float alike = std::max (0.0f, same / all), share = alike * alike * alike * alike;

        for (const auto i : { re, im })
            first[0][i] = first[1][i] = 0.5f * share * (frames.spectra[0][(std::size_t) frame][i] + frames.spectra[1][(std::size_t) frame][i]);
    }
}
}
