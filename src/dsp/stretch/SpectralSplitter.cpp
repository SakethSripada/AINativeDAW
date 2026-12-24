#include "SpectralSplitter.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** About 43 ms, which tells the tones of a chord apart and still is short beside a note. */
int sizeFor (double sampleRate)
{
    int size = 512;
    while (size < sampleRate * 0.032) size *= 2;
    return size;
}
}

SpectralSplitter::SpectralSplitter (Recording& s, int framesAround)
    : channels (s.channels()), size (sizeFor (s.sampleRate())), bins (size / 2 + 1), source (s), around (framesAround), hop (size / 4), window ((std::size_t) size),
      firstView (*this, 0, s), restView (*this, 1, s)
{
    for (int i = 0; i < size; ++i) window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / size));
}

void SpectralSplitter::read (int part, std::int64_t start, int count, float* const* destination)
{
    const std::int64_t length = (std::int64_t) hopsPerBlock * hop;

    for (int done = 0; done < count;)
    {
        const auto at = start + done, number = at >= 0 ? at / length : -1;
        const auto offset = at - number * length;
        const auto n = (int) std::min<std::int64_t> (count - done, length - offset);

        if (at < 0 || at >= source.frames())
        {
            const auto silent = at < 0 ? (int) std::min<std::int64_t> (count - done, -at) : count - done;
            for (int c = 0; c < source.channels(); ++c) std::fill_n (destination[c] + done, silent, 0.0f);
            done += silent;
            continue;
        }

        const auto& audio = block (number).audio[part];
        for (int c = 0; c < source.channels(); ++c) std::copy_n (audio[c].data() + offset, n, destination[c] + done);
        done += n;
    }
}

const SpectralSplitter::Block& SpectralSplitter::block (std::int64_t number)
{
    const auto known = std::find_if (blocks.begin(), blocks.end(), [&] (auto& b) { return b.number == number; });
    if (known != blocks.end()) blocks.splice (blocks.begin(), blocks, known);
    else                       blocks.push_front (split (number));

    if (blocks.size() > mostKept) blocks.pop_back();
    return blocks.front();
}

SpectralSplitter::Block SpectralSplitter::split (std::int64_t number)
{
    constexpr int overlap = 3;                                      // frames that reach into the block from outside
    constexpr int written = hopsPerBlock + overlap;
    const int measured = written + 2 * around;
    const auto length = hopsPerBlock * hop;

    // The first frame that is written ends one hop into the block.
    const auto first = number * length - (std::int64_t) (overlap + around) * hop;
    const int total = (measured - 1) * hop + size;
    std::vector<float> audio[Recording::maxChannels];
    float* pointers[Recording::maxChannels] {};
    for (int c = 0; c < channels; ++c) { audio[c].resize ((std::size_t) total); pointers[c] = audio[c].data(); }
    source.read (first, total, pointers);

    Frames frames;
    frames.levels.resize ((std::size_t) (measured * bins));
    AlignedVector time ((std::size_t) size);

    for (int c = 0; c < channels; ++c)
        for (int f = 0; f < measured; ++f)
        {
            for (int i = 0; i < size; ++i) time[(std::size_t) i] = window[(std::size_t) i] * audio[c][(std::size_t) (f * hop + i)];
            auto& spectrum = frames.spectra[c].emplace_back ((std::size_t) size);
            fft.forward (time.data(), spectrum.data());
            auto* level = frames.levels.data() + f * bins;
            level[0] += std::abs (spectrum[0]);
            level[bins - 1] += std::abs (spectrum[1]);
            for (int b = 1; b < bins - 1; ++b) level[b] += std::hypot (spectrum[(std::size_t) (2 * b)], spectrum[(std::size_t) (2 * b + 1)]);
        }

    Block result { number, {} };
    for (auto& part : result.audio)
        for (int c = 0; c < channels; ++c) part[c].resize ((std::size_t) length);

    Spectrum taken[Recording::maxChannels];
    for (auto& t : taken) t.resize ((std::size_t) size);

    for (int f = 0; f < written; ++f)
    {
        take (frames, f + around, taken);
        const int at = (f - overlap) * hop;

        for (int c = 0; c < channels; ++c)
            for (int part : { 0, 1 })
            {
                if (part == 1)
                    for (int i = 0; i < size; ++i) taken[c][(std::size_t) i] = frames.spectra[c][(std::size_t) (f + around)][(std::size_t) i] - taken[c][(std::size_t) i];

                fft.inverse (taken[c].data(), time.data());
                constexpr float overlapped = 1.5f;                  // what the squared windows add up to
                for (int i = std::max (0, -at), end = std::min (size, length - at); i < end; ++i)
                    result.audio[part][c][(std::size_t) (at + i)] += time[(std::size_t) i] * window[(std::size_t) i] / overlapped;
            }
    }

    return result;
}
}
