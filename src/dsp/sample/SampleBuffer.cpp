#include "SampleBuffer.h"
#include "dsp/core/Kaiser.h"
#include "dsp/delay/SincTable.h"
#include <array>

namespace daw::dsp
{
namespace
{
constexpr int halfbandReach = 71;                       // an odd reach, since even taps are zero

/** One side of a linear-phase halfband low-pass: 143 taps, 110 dB, passing 0.225 of the rate.
    Entry i is the tap at distance 2i + 1. */
std::array<float, (halfbandReach + 1) / 2> designHalfband()
{
    std::array<double, (halfbandReach + 1) / 2> taps {};
    double sum = 0;

    for (std::size_t i = 0; i < taps.size(); ++i)
    {
        const double distance = 2.0 * (double) i + 1.0;
        taps[i] = 0.5 * sinc (distance * 0.5) * kaiserWindow (distance / (halfbandReach + 1), 11.2);
        sum += taps[i];
    }

    std::array<float, (halfbandReach + 1) / 2> result {};

    for (std::size_t i = 0; i < taps.size(); ++i)
        result[i] = (float) (taps[i] * 0.25 / sum);     // both sides sum to a half, as does the centre

    return result;
}

/** Frame n of the result lines up with frame 2n of the input. */
std::vector<float> halve (const std::vector<float>& padded)
{
    static const auto taps = designHalfband();
    constexpr int padding = SampleBuffer::padding;
    const auto inputFrames = (std::int64_t) padded.size() - 2 * padding;
    const auto outputFrames = (inputFrames + 1) / 2;
    std::vector<float> result ((std::size_t) (outputFrames + 2 * padding));
    const float* in = padded.data() + padding;

    // The filter rings past both ends of the audio, so part of the padding is computed too.
    for (std::int64_t n = -padding / 2; n < outputFrames + padding / 2; ++n)
    {
        const auto at = [&] (std::int64_t i) { return i >= -padding && i < inputFrames + padding ? in[i] : 0.0f; };
        const auto centre = 2 * n;
        float sum = 0.5f * at (centre);

        if (centre - halfbandReach >= -padding && centre + halfbandReach < inputFrames + padding)
        {
            for (std::size_t i = 0; i < taps.size(); ++i)
            {
                const auto distance = 2 * (std::int64_t) i + 1;
                sum += taps[i] * (in[centre - distance] + in[centre + distance]);
            }
        }
        else
        {
            for (std::size_t i = 0; i < taps.size(); ++i)
            {
                const auto distance = 2 * (std::int64_t) i + 1;
                sum += taps[i] * (at (centre - distance) + at (centre + distance));
            }
        }

        result[(std::size_t) (n + padding)] = sum;
    }

    return result;
}
}

std::shared_ptr<const SampleBuffer> SampleBuffer::create (std::span<const float> left, std::span<const float> right,
                                                          double sampleRate)
{
    std::shared_ptr<SampleBuffer> buffer (new SampleBuffer());
    buffer->frames = (std::int64_t) left.size();
    buffer->rate = sampleRate;
    buffer->stereo = ! right.empty();
    buffer->octaves.resize ((std::size_t) numOctaves);

    for (std::size_t channel = 0; channel < (buffer->stereo ? 2u : 1u); ++channel)
    {
        const auto source = channel == 0 ? left : right;
        auto& data = buffer->octaves[0].channels[channel];
        data.resize (left.size() + 2 * (std::size_t) padding);

        for (std::size_t i = 0; i < std::min (left.size(), source.size()); ++i)
        {
            const float x = isUsable (source[i]) ? source[i] : 0.0f;
            data[i + (std::size_t) padding] = x;
            buffer->peakLevel = std::max (buffer->peakLevel, std::abs (x));
        }

        for (std::size_t octave = 1; octave < (std::size_t) numOctaves; ++octave)
            buffer->octaves[octave].channels[channel] = halve (buffer->octaves[octave - 1].channels[channel]);
    }

    return buffer;
}
}
