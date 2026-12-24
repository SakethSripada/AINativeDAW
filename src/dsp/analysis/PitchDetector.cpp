#include "PitchDetector.h"
#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include <bit>

namespace daw::dsp
{
namespace
{
constexpr double lowestHz = 25, highestHz = 2500;
constexpr float clearEnough = 0.8f;

struct Frame
{
    double period = 0;                                  // samples
    float clarity = 0;
    double weight = 0;                                  // RMS level
};

/** Measures how well a stretch of audio matches itself at every lag. */
class PeriodFinder
{
public:
    explicit PeriodFinder (std::size_t windowLength)
        : window (windowLength), fft ((int) std::bit_ceil (std::max<std::size_t> (windowLength * 2, 32))),
          centered ((std::size_t) fft.size()), spectrum (centered.size()), repeats (centered.size()), similarity (windowLength / 2 + 2)
    {
    }

    Frame analyze (const float* audio, std::size_t shortestLag, std::size_t longestLag)
    {
        double energy = 0, mean = 0;

        for (std::size_t i = 0; i < window; ++i)
            mean += audio[i] / (double) window;

        // What follows the window stays silent, so that the end never meets the start.
        for (std::size_t i = 0; i < window; ++i)
        {
            centered[i] = (float) (audio[i] - mean);
            energy += (double) centered[i] * centered[i];
        }

        if (energy / (double) window < 1.0e-10)
            return {};

        // The inverse transform of the power spectrum is the audio's product with itself at every lag.
        fft.forward (centered.data(), spectrum.data());
        spectrum[0] *= spectrum[0];
        spectrum[1] *= spectrum[1];

        for (std::size_t i = 2; i < spectrum.size(); i += 2)
        {
            spectrum[i] = spectrum[i] * spectrum[i] + spectrum[i + 1] * spectrum[i + 1];
            spectrum[i + 1] = 0;
        }

        fft.inverse (spectrum.data(), repeats.data());

        // Normalized square difference: 1 where the audio repeats exactly.
        double both = 2.0 * energy;

        for (std::size_t lag = 0; lag < similarity.size(); ++lag)
        {
            similarity[lag] = both > 1.0e-15 ? 2.0 * repeats[lag] / both : 0.0;
            both -= (double) centered[lag] * centered[lag] + (double) centered[window - 1 - lag] * centered[window - 1 - lag];
        }

        return choosePeak (shortestLag, std::min (longestLag, similarity.size() - 2), std::sqrt (energy / (double) window));
    }

private:
    Frame choosePeak (std::size_t shortestLag, std::size_t longestLag, double level) const
    {
        std::vector<std::size_t> peaks;
        std::size_t lag = 1;

        // The peak at zero lag says nothing, so skip it.
        while (lag < longestLag && similarity[lag] > 0.0)
            ++lag;

        while (lag < longestLag)
        {
            while (lag < longestLag && similarity[lag] <= 0.0)
                ++lag;

            auto best = lag;

            while (lag < longestLag && similarity[lag] > 0.0)
            {
                if (similarity[lag] > similarity[best])
                    best = lag;

                ++lag;
            }

            if (best >= shortestLag && best < longestLag)
                peaks.push_back (best);
        }

        if (peaks.empty())
            return {};

        double highest = 0;

        for (auto p : peaks)
            highest = std::max (highest, summit (p).height);

        // The first peak that is nearly as high as the highest. Later ones are multiples of the period.
        const auto chosen = *std::find_if (peaks.begin(), peaks.end(), [&] (std::size_t p) { return summit (p).height >= 0.9 * highest; });
        double period = summit (chosen).lag;

        // Several periods together pin the length down far more precisely than one.
        for (double multiple = 2; period * multiple < (double) similarity.size() - 3.0; multiple *= 2)
        {
            auto near = (std::size_t) std::lround (period * multiple);

            while (near + 2 < similarity.size() && similarity[near + 1] > similarity[near])  ++near;
            while (near > 2 && similarity[near - 1] > similarity[near])                      --near;

            if (similarity[near] < 0.8 * similarity[chosen] || std::abs ((double) near - period * multiple) > 0.25 * period)
                break;

            period = summit (near).lag / multiple;
        }

        return { period, (float) std::min (1.0, summit (chosen).height), level };
    }

    struct Summit { double lag, height; };

    /** The top of the parabola through a peak and its neighbors. The samples alone would miss
        the peaks of high notes, whose periods are only a few samples long. */
    Summit summit (std::size_t lag) const
    {
        const double a = similarity[lag - 1], b = similarity[lag], c = similarity[lag + 1], bend = a - 2.0 * b + c;
        const double offset = bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
        return { (double) lag + offset, b - 0.25 * (a - c) * offset };
    }

    std::size_t window;
    Fft fft;
    AlignedVector centered, spectrum, repeats;
    std::vector<double> similarity;
};
}

std::optional<PitchEstimate> detectRootPitch (const SampleBuffer& buffer)
{
    // Half the usual rate still gives the highest pitches eight samples per period.
    int octave = 0;

    while (octave + 1 < SampleBuffer::numOctaves && buffer.sampleRate() / (1 << (octave + 1)) > 20000.0)
        ++octave;

    const double rate = buffer.sampleRate() / (1 << octave);
    const auto numFrames = (std::size_t) std::min ((double) buffer.numFrames (octave), rate * 6.0);
    const auto window = std::min (numFrames, (std::size_t) (rate * 0.18));
    const auto shortestLag = (std::size_t) (rate / highestHz);

    if (window < shortestLag * 8)
        return std::nullopt;

    PeriodFinder finder (window);
    std::vector<Frame> frames;
    std::vector<float> mono (window);
    const float* left = buffer.channel (0, octave);
    const float* right = buffer.channel (1, octave);

    for (std::size_t start = 0; start + window <= numFrames; start += window / 2)
    {
        for (std::size_t i = 0; i < window; ++i)
            mono[i] = 0.5f * (left[start + i] + right[start + i]);

        if (const auto frame = finder.analyze (mono.data(), shortestLag, (std::size_t) (rate / lowestHz) + 2); frame.clarity >= clearEnough)
            frames.push_back (frame);
    }

    if (frames.empty())
        return std::nullopt;

    // The median by level ignores both the drop at the start of an 808 and a noisy tail.
    std::sort (frames.begin(), frames.end(), [] (const Frame& a, const Frame& b) { return a.period < b.period; });
    double total = 0, reached = 0;

    for (auto& f : frames)
        total += f.weight;

    const auto median = std::find_if (frames.begin(), frames.end(), [&] (const Frame& f) { return (reached += f.weight) >= total * 0.5; });
    const double center = median != frames.end() ? median->period : frames.back().period;

    double sum = 0, weights = 0, clarity = 0;

    for (auto& f : frames)
        if (std::abs (std::log2 (f.period / center)) < 0.25 / 12.0)
        {
            const double weight = f.weight * f.clarity;
            sum += weight * std::log2 (f.period);
            clarity += weight * f.clarity;
            weights += weight;
        }

    PitchEstimate estimate;
    estimate.hz = rate / std::exp2 (sum / weights);
    estimate.semitones = 69.0 + 12.0 * std::log2 (estimate.hz / 440.0);
    estimate.clarity = (float) (clarity / weights);
    return estimate;
}
}
