#include "ResponseMath.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include <bit>
#include <complex>

namespace daw::dsp::response
{
std::vector<float> minimumPhase (int size, double sampleRate, const GainDb& gainDb)
{
    const auto n = (std::size_t) size;
    const int half = size / 2;
    Fft fft (size);
    AlignedVector spectrum (n), cepstrum (n);
    const auto logGain = [&] (int bin) { return (float) (gainDb (std::max (1.0, bin * sampleRate / size)) * 0.11512925464970229); };

    spectrum[0] = logGain (0);
    spectrum[1] = logGain (half);
    for (int bin = 1; bin < half; ++bin)
        spectrum[(std::size_t) (2 * bin)] = logGain (bin);

    // Of all filters with this gain, the one that is over soonest has no cepstrum before time zero.
    fft.inverse (spectrum.data(), cepstrum.data());
    for (int i = 1; i < half; ++i)
        cepstrum[(std::size_t) i] *= 2.0f;
    std::fill (cepstrum.begin() + half + 1, cepstrum.end(), 0.0f);

    fft.forward (cepstrum.data(), spectrum.data());
    spectrum[0] = std::exp (spectrum[0]);
    spectrum[1] = std::exp (spectrum[1]);
    for (std::size_t i = 2; i < n; i += 2)
    {
        const auto value = std::exp (std::complex<double> (spectrum[i], spectrum[i + 1]));
        spectrum[i] = (float) value.real();
        spectrum[i + 1] = (float) value.imag();
    }

    fft.inverse (spectrum.data(), cepstrum.data());
    return { cepstrum.begin(), cepstrum.end() };
}

double curveAt (std::span<const CurvePoint> points, double hz)
{
    if (hz <= points.front().hz) return points.front().db;

    for (std::size_t i = 1; i < points.size(); ++i)
        if (hz < points[i].hz)
        {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            return a.db + (b.db - a.db) * std::log (hz / a.hz) / std::log (b.hz / a.hz);
        }

    return points.back().db;
}

double bell (double hz, double center, double db, double octaves)
{
    const double distance = std::log2 (hz / center) / (0.5 * octaves);
    return db / (1.0 + distance * distance);
}

std::vector<float> whiteNoise (std::size_t length, unsigned seed)
{
    Random random (seed);
    std::vector<float> noise (length);
    for (auto& x : noise) x = random.bipolar() * 1.7320508f;
    return noise;
}

double octaveGain (int octave, double hz)
{
    const double place = std::log2 (std::max (hz, 1.0) / centerOf (octave));
    if ((octave == 0 && place <= 0) || (octave == numOctaves - 1 && place >= 0)) return 1;
    return std::abs (place) >= 1 ? 0.0 : std::cos (0.5 * pi * place);
}

double Octaves::at (double hz) const
{
    const double place = std::clamp (std::log2 (std::max (hz, 1.0) / centerOf (0)), 0.0, numOctaves - 1.0);
    const auto below = (std::size_t) std::min (place, numOctaves - 2.0);
    return values[below] + (place - (double) below) * (values[below + 1] - values[below]);
}

int transformSize (std::size_t length)      { return (int) std::bit_ceil (std::max<std::size_t> (length, 32)); }

void addNoise (std::vector<float>& to, double sampleRate, const NoiseField& field)
{
    const int size = transformSize (to.size());
    const auto n = (std::size_t) size;
    Fft fft (size);
    AlignedVector time (n), spectrum (n), other (n), band (n);

    const auto transform = [&] (unsigned seed, AlignedVector& result)
    {
        const auto noise = whiteNoise (n, seed);
        std::copy (noise.begin(), noise.end(), time.begin());
        fft.forward (time.data(), result.data());
    };

    transform (field.seed, spectrum);
    transform (field.otherSeed, other);

    // What is too low to be heard would only use up room.
    for (std::size_t i = 2; i < n; ++i)
    {
        const double hz = (double) (i / 2) * sampleRate / size, kept = hz * hz / (hz * hz + 625);
        spectrum[i] *= (float) kept;
        other[i] *= (float) kept;
    }

    constexpr int step = 32;                            // the power moves too slowly to look at every sample

    for (int octave = 0; octave < numOctaves; ++octave)
    {
        const float fromOther = (float) field.shared.values[(std::size_t) octave], own = std::sqrt (1.0f - fromOther * fromOther);

        for (std::size_t i = 0; i < n; ++i)
        {
            const double hz = i < 2 ? (i == 0 ? 0.0 : sampleRate * 0.5) : (double) (i / 2) * sampleRate / size;
            band[i] = (float) octaveGain (octave, hz) * (own * spectrum[i] + fromOther * other[i]);
        }

        band[0] = 0;
        fft.inverse (band.data(), time.data());

        const auto levelAt = [&] (std::size_t sample) { return (float) std::sqrt (std::max (0.0, field.power (octave, (double) sample / sampleRate))); };
        float level = levelAt (0);

        for (std::size_t start = 0; start < to.size(); start += step)
        {
            const float next = levelAt (start + step), slope = (next - level) / step;
            for (std::size_t i = start; i < std::min (to.size(), start + step); ++i)
                to[i] += time[i] * (level + slope * (float) (i - start));
            level = next;
        }
    }
}

double loudness (const std::vector<float>& response)
{
    // Three poles that fall by 3 dB per octave together.
    double a = 0, b = 0, c = 0, sum = 0, own = 0, pa = 0, pb = 0, pc = 0;
    const auto pink = [] (double& x, double& y, double& z, double in)
    {
        x = 0.99765 * x + in * 0.0990460;
        y = 0.96300 * y + in * 0.2965164;
        z = 0.57000 * z + in * 1.0526913;
        return x + y + z + in * 0.1848;
    };

    // The filter rings on after a short response.
    constexpr int ringing = 20000;
    for (const float in : response)    { const double y = pink (a, b, c, in); sum += y * y; }
    for (int i = 0; i < ringing; ++i)  { const double y = pink (a, b, c, 0); sum += y * y; }
    for (int i = 0; i <= ringing; ++i) { const double y = pink (pa, pb, pc, i == 0 ? 1 : 0); own += y * y; }
    return sum / own;
}
}
