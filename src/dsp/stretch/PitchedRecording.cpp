#include "PitchedRecording.h"
#include "dsp/core/Kaiser.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr int zeroCrossings = 24;
}

PitchedRecording::PitchedRecording (Recording& s, double f)
    : Recording (s.channels(), (std::int64_t) std::ceil ((double) s.frames() / f), s.sampleRate()), source (s), factor (f)
{
    // Played faster, what would come out above the highest frequency has to go first.
    const double cutoff = std::min (1.0, 1.0 / factor) * 0.97;
    halfWidth = (int) std::ceil (zeroCrossings / cutoff);
    const int width = 2 * halfWidth;
    const double shape = kaiserBeta (90);
    table.resize ((std::size_t) ((positions + 1) * width));

    for (int p = 0; p <= positions; ++p)
    {
        auto* row = table.data() + p * width;
        double sum = 0;

        for (int i = 0; i < width; ++i)
        {
            const double x = i - halfWidth + 1 - (double) p / positions, value = sinc (x * cutoff) * kaiserWindow (x / halfWidth, shape);
            row[i] = (float) value;
            sum += value;
        }

        for (int i = 0; i < width; ++i) row[i] = (float) (row[i] / sum);
    }
}

void PitchedRecording::read (std::int64_t start, int count, float* const* destination)
{
    for (int done = 0; done < count;)
    {
        const auto at = start + done, number = (at >= 0 ? at : at - blockSize + 1) / blockSize;
        auto known = std::find_if (blocks.begin(), blocks.end(), [&] (auto& b) { return b.number == number; });

        if (known != blocks.end()) blocks.splice (blocks.begin(), blocks, known);
        else
        {
            auto& block = blocks.emplace_front();
            block.number = number;
            float* pointers[maxChannels] {};
            for (int c = 0; c < channels(); ++c) { block.audio[c].resize (blockSize); pointers[c] = block.audio[c].data(); }
            make (number * blockSize, blockSize, pointers);
            if (blocks.size() > mostKept) blocks.pop_back();
        }

        const auto offset = at - number * blockSize;
        const auto n = (int) std::min<std::int64_t> (count - done, blockSize - offset);
        for (int c = 0; c < channels(); ++c) std::copy_n (blocks.front().audio[c].data() + offset, n, destination[c] + done);
        done += n;
    }
}

void PitchedRecording::make (std::int64_t start, int count, float* const* destination)
{
    const int width = 2 * halfWidth;
    const auto first = (std::int64_t) std::floor ((double) start * factor) - halfWidth + 1;
    const auto needed = (int) std::ceil (count * factor) + width + 2;
    float* pointers[maxChannels] {};

    for (int c = 0; c < channels(); ++c)
    {
        input[c].resize ((std::size_t) needed);
        pointers[c] = input[c].data();
    }

    source.read (first, needed, pointers);

    for (int n = 0; n < count; ++n)
    {
        const double at = (double) (start + n) * factor, whole = std::floor (at), place = (at - whole) * positions;
        const auto row = std::min (positions - 1, (int) place);
        const float between = (float) (place - row);
        const auto* a = table.data() + row * width;
        const auto offset = (std::int64_t) whole - halfWidth + 1 - first;

        for (int c = 0; c < channels(); ++c)
        {
            const auto* x = input[c].data() + offset;
            float low = 0, high = 0;
            for (int i = 0; i < width; ++i) { low += x[i] * a[i]; high += x[i] * a[i + width]; }
            destination[c][n] = low + between * (high - low);
        }
    }
}
}
