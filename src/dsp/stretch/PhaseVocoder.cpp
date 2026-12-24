#include "PhaseVocoder.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
PhaseVocoder::PhaseVocoder (Recording& s, const TimeMap& m, int n, std::int64_t start)
    : source (s), map (m), size (n), hop (n / 4), channels (s.channels()), window ((std::size_t) n),
      nextFrame (start - n + n / 4), position (start), time ((std::size_t) n), power ((std::size_t) n / 2 + 1)
{
    for (int i = 0; i < size; ++i) window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / size));
    for (auto* spectra : { &now, &before, &last }) spectra->assign ((std::size_t) channels, AlignedVector ((std::size_t) size));
    for (auto& s2 : sum) s2.assign ((std::size_t) size, 0.0f);
    read1.resize ((std::size_t) size);
    read2.resize ((std::size_t) size);
}

void PhaseVocoder::read (int count, float* const* destination)
{
    for (int done = 0; done < count;)
    {
        while (nextFrame <= position) add();

        const auto n = (int) std::min<std::int64_t> (count - done, nextFrame - position);
        for (int c = 0; c < channels; ++c)
        {
            auto& s = sum[c];
            std::copy_n (s.begin(), n, destination[c] + done);
            std::copy (s.begin() + n, s.end(), s.begin());
            std::fill (s.end() - n, s.end(), 0.0f);
        }

        position += n;
        done += n;
    }
}

void PhaseVocoder::transform (std::int64_t start, std::vector<AlignedVector>& spectra)
{
    float* const pointers[] = { read1.data(), read2.data() };
    source.read (start, size, pointers);

    for (int c = 0; c < channels; ++c)
    {
        for (int i = 0; i < size; ++i) time[(std::size_t) i] = pointers[c][i] * window[(std::size_t) i];
        fft.forward (time.data(), spectra[(std::size_t) c].data());
    }
}

void PhaseVocoder::add()
{
    // The middle of the piece is what the map is about.
    const auto from = std::llround (map.inputAt ((double) (nextFrame + size / 2))) - size / 2;
    transform (from, now);

    if (! isFirst)
    {
        transform (from - hop, before);
        turn();
    }

    isFirst = false;
    constexpr float overlapped = 1.5f;
    const auto offset = (int) (nextFrame - position);               // before the first output there is nothing to keep

    for (int c = 0; c < channels; ++c)
    {
        fft.inverse (now[(std::size_t) c].data(), time.data());
        for (int i = std::max (0, -offset); i < size && offset + i < size; ++i)
            sum[c][(std::size_t) (offset + i)] += time[(std::size_t) i] * window[(std::size_t) i] / overlapped;
    }

    std::swap (now, last);
    nextFrame += hop;
}

/** Each wave has moved on between `before` and `now` as it should between `last` and what is written next. */
void PhaseVocoder::turn()
{
    const int bins = size / 2;                                      // the highest is left alone
    std::fill (power.begin(), power.end(), 0.0f);
    for (auto& spectrum : now)
        for (int b = 1; b < bins; ++b)
        {
            const float re = spectrum[(std::size_t) (2 * b)], im = spectrum[(std::size_t) (2 * b + 1)];
            power[(std::size_t) b] += re * re + im * im;
        }

    peaks.clear();
    for (int b = 1; b < bins; ++b)
    {
        const auto at = [&] (int i) { return i > 0 && i < bins ? power[(std::size_t) i] : 0.0f; };
        if (at (b) > at (b - 1) && at (b) >= at (b + 1) && at (b) > at (b - 2) && at (b) >= at (b + 2)) peaks.push_back (b);
    }

    for (std::size_t i = 0; i < peaks.size(); ++i)
    {
        const int peak = peaks[i];
        const auto valley = [&] (int a, int b) { return (int) (std::min_element (power.begin() + a, power.begin() + b + 1) - power.begin()); };
        const int from = i == 0 ? 1 : valley (peaks[i - 1], peak), to = i + 1 < peaks.size() ? valley (peak, peaks[i + 1]) : bins;

        float re = 0, im = 0;
        for (std::size_t c = 0; c < now.size(); ++c)
        {
            const float a = last[c][(std::size_t) (2 * peak)], b = last[c][(std::size_t) (2 * peak + 1)];
            const float x = before[c][(std::size_t) (2 * peak)], y = before[c][(std::size_t) (2 * peak + 1)];
            re += a * x + b * y;
            im += b * x - a * y;
        }

        const float length = std::sqrt (re * re + im * im);
        if (length < 1.0e-20f) continue;
        re /= length;
        im /= length;

        for (auto& spectrum : now)
            for (int b = from; b < to; ++b)
            {
                float& x = spectrum[(std::size_t) (2 * b)];
                float& y = spectrum[(std::size_t) (2 * b + 1)];
                const float turned = x * re - y * im;
                y = x * im + y * re;
                x = turned;
            }
    }
}
}
