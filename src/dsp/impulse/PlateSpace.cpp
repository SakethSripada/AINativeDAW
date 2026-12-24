#include "PlateSpace.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/impulse/ResponseMath.h"
#include <complex>

namespace daw::dsp
{
namespace
{
using namespace response;

constexpr double rate = 48000;

/** A spectrum that waves are added to, each with its own phase at every frequency. */
struct WaveSum
{
    explicit WaveSum (int transformLength) : size (transformLength), bins ((std::size_t) size / 2) {}

    int size;
    std::vector<std::complex<double>> bins;

    double hzOf (std::size_t bin) const             { return (double) bin * rate / size; }

    void addTo (std::vector<float>& path, float gain = 1) const
    {
        Fft fft (size);
        AlignedVector spectrum ((std::size_t) size), time (spectrum.size());
        for (std::size_t bin = 1; bin < bins.size(); ++bin)
        {
            spectrum[2 * bin] = (float) bins[bin].real();
            spectrum[2 * bin + 1] = (float) bins[bin].imag();
        }
        fft.inverse (spectrum.data(), time.data());
        for (std::size_t i = 0; i < std::min (path.size(), time.size()); ++i) path[i] += gain * time[i];
    }
};

struct Plate
{
    explicit Plate (const PlateSpace& s) : space (s)
    {
        for (std::size_t i = 0; i < numOctaves; ++i)
        {
            const double hz = centerOf ((int) i), place = std::clamp (std::log (hz / 200) / std::log (50.0), 0.0, 1.2);
            time.values[i] = s.lowSeconds * std::pow (s.highSeconds / s.lowSeconds, place);
            level.values[i] = std::pow (10.0, s.brightness * std::log2 (hz / 1000) * 0.1);
        }

        for (std::size_t bin = 1; bin < bins.size(); ++bin)
        {
            const double hz = (double) bin * rate / size, speed = 2 * std::sqrt (s.stiffness * twoPi * hz);
            bins[bin] = { 1 / speed, std::sqrt (twoPi * hz / s.stiffness), std::log (level.at (hz) / speed), -6 * std::log (10.0) / time.at (hz) };
        }
    }

    static constexpr double mixingSeconds = 0.05;
    static constexpr int size = 8192;                   // of the transform for the first waves

    const PlateSpace& space;
    Octaves time, level;

    /** What every wave of one frequency has in common: high ones run faster, so a click spreads out. */
    struct Bin { double secondsPerMeter, radiansPerMeter, logPower, logDecay; };
    std::vector<Bin> bins = std::vector<Bin> ((std::size_t) size / 2);

    static double fade (double seconds)             { return seconds >= mixingSeconds ? 0.0 : 0.5 + 0.5 * std::cos (pi * seconds / mixingSeconds); }

    void addWaves (WaveSum& sum, std::array<double, 2> from, std::array<double, 2> to) const
    {
        const double farthest = mixingSeconds / bins.back().secondsPerMeter;
        const int mostX = (int) std::ceil (farthest / (2 * space.length)), mostY = (int) std::ceil (farthest / (2 * space.width));

        for (int x = -mostX; x <= mostX; ++x)
            for (int y = -mostY; y <= mostY; ++y)
                for (int flips = 0; flips < 4; ++flips)
                {
                    const double dx = 2 * x * space.length + (flips & 1 ? -from[0] : from[0]) - to[0], dy = 2 * y * space.width + (flips & 2 ? -from[1] : from[1]) - to[1];
                    const double distance = std::hypot (dx, dy), sign = flips == 1 || flips == 2 ? -1 : 1;
                    if (distance < farthest) addWave (sum, distance, sign);
                }
    }

    void addWave (WaveSum& sum, double distance, double sign) const
    {
        // Those of low frequency come later, and what comes late is part of the noise.
        for (auto bin = bins.size(); --bin > 0;)
        {
            const auto& b = bins[bin];
            const double seconds = distance * b.secondsPerMeter;
            if (seconds >= mixingSeconds) break;
            sum.bins[bin] += std::polar (sign * std::sqrt (fade (seconds) / std::max (distance, 0.05)) * std::exp (0.5 * (b.logPower + b.logDecay * seconds)), -distance * b.radiansPerMeter);
        }
    }
};

/** Slow, smooth, repeatable wandering between -1 and 1 along the frequencies. */
double wander (unsigned seed, double place)
{
    const auto whole = (std::uint64_t) place;
    const double t = place - (double) whole, s = t * t * (3 - 2 * t);
    return Random::hash (seed, whole) * (1 - s) + Random::hash (seed, whole + 1) * s;
}
}

ImpulsePtr makePlate (const PlateSpace& space, unsigned seed)
{
    const Plate plate (space);
    const auto numFrames = (std::size_t) (space.lowSeconds * 1.4 * rate);
    const auto at = [&] (double x, double y) { return std::array { x * space.length, y * space.width }; };
    const std::array drivers { at (0.41, 0.36), at (0.57, 0.61) }, pickups { at (0.17, 0.42), at (0.83, 0.55) };

    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;
    using P = ConvolutionKernel;

    for (auto [path, from, to] : { std::array { (int) P::leftToLeft, 0, 0 }, { (int) P::leftToRight, 0, 1 }, { (int) P::rightToRight, 1, 1 }, { (int) P::rightToLeft, 1, 0 } })
    {
        auto& response = result->paths[(std::size_t) path];
        response.assign (numFrames, 0.0f);

        WaveSum waves (Plate::size);
        plate.addWaves (waves, drivers[(std::size_t) from], pickups[(std::size_t) to]);
        waves.addTo (response);

        NoiseField noise;
        noise.seed = seed * 16 + (unsigned) (from * 2 + to);
        noise.otherSeed = noise.seed;
        noise.power = [&, density = twoPi / (space.length * space.width * rate)] (int octave, double seconds)
        {
            const auto i = (std::size_t) octave;
            return density * plate.level.values[i] * (1 - Plate::fade (seconds)) * std::pow (10.0, -6 * seconds / plate.time.values[i]);
        };
        addNoise (response, rate, noise);
    }

    return result;
}

ImpulsePtr makeSprings (const SpringSpace& space, unsigned seed)
{
    const auto numFrames = (std::size_t) (space.seconds * 1.4 * rate);
    const int size = transformSize (numFrames * 2);
    const double top = 0.94 * space.cutoff;
    std::vector<std::vector<float>> coils;

    for (std::size_t coil = 0; coil < space.delays.size(); ++coil)
    {
        WaveSum sum (size);
        double phase = 0, uneven = 0;

        for (std::size_t bin = 1; bin < sum.bins.size(); ++bin)
        {
            const double hz = sum.hzOf (bin), step = twoPi * rate / size;
            if (hz >= top) break;

            // Waves slow down toward the cutoff, so a click arrives as a rising chirp.
            const double ratio = hz / space.cutoff, delay = space.delays[coil] / std::sqrt (1 - ratio * ratio);
            phase += delay * step;
            uneven += 0.004 * space.looseness * wander (seed * 8 + (unsigned) coil, hz / 60) * step;

            const double edge = std::min ({ 1.0, (top - hz) / (0.15 * top), hz / 90 }), loss = std::pow (10.0, -3 * 2 * delay / space.seconds * (0.8 + 0.5 * ratio));
            double level = edge * std::sqrt (1 - loss * loss);

            for (int trip = 0; level > 1.0e-5 && trip < 200; ++trip)
            {
                const double ways = 2 * trip + 1;
                if (ways * delay > 0.9 * (double) numFrames / rate) break;
                sum.bins[bin] += std::polar (level, -(ways * phase + ways * ways * 0.25 * uneven));
                level *= loss;
            }
        }

        coils.emplace_back (numFrames, 0.0f);
        sum.addTo (coils.back());
    }

    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;
    using P = ConvolutionKernel;

    // One coil belongs to each side and the third to both.
    const auto mixed = [&] (float own, float other, float middle, float sign)
    {
        std::vector<float> path (numFrames);
        for (std::size_t i = 0; i < numFrames; ++i) path[i] = own * coils[0][i] + other * coils[1][i] + sign * middle * coils[2][i];
        return path;
    };
    result->paths[P::leftToLeft] = mixed (0.8f, 0.15f, 0.55f, 1);
    result->paths[P::rightToRight] = mixed (0.15f, 0.8f, 0.55f, -1);
    result->paths[P::leftToRight] = mixed (0.35f, 0.2f, 0.3f, -1);
    result->paths[P::rightToLeft] = mixed (0.2f, 0.35f, 0.3f, 1);

    for (std::size_t path = 0; path < result->paths.size(); ++path)
    {
        double energy = 0;
        for (const float x : result->paths[path]) energy += (double) x * x;

        NoiseField noise;
        noise.seed = noise.otherSeed = seed * 16 + (unsigned) path;
        noise.power = [&, start = energy * space.wash * 13.8 / (space.seconds * 0.7 * rate)] (int octave, double seconds)
        {
            const double hz = centerOf (octave);
            return hz < 100 || hz > space.cutoff ? 0.0 : start * std::min (1.0, seconds / 0.05) * std::pow (10.0, -6 * seconds / (space.seconds * 0.7));
        };
        addNoise (result->paths[path], rate, noise);
    }

    return result;
}
}
