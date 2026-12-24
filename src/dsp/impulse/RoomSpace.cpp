#include "RoomSpace.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"

namespace daw::dsp
{
namespace
{
using namespace response;
using Point = std::array<double, 3>;

constexpr double rate = 48000, speedOfSound = 343;

struct Box
{
    explicit Box (const RoomSpace& s) : space (s)
    {
        const auto [l, w, h] = s.meters;
        volume = l * w * h;
        surface = 2 * (l * w + l * h + w * h);
        mixingSeconds = std::clamp (0.006 * std::sqrt (volume), 0.04, 0.12);

        constexpr std::array<CurvePoint, 4> places { { { 63, 0 }, { 500, 0 }, { 4000, 0 }, { 16000, 0 } } };
        auto points = places;
        for (std::size_t i = 0; i < points.size(); ++i) points[i].db = std::log2 (s.decay[i]);
        for (std::size_t i = 0; i < numOctaves; ++i)
        {
            const double hz = centerOf ((int) i);
            time.values[i] = s.seconds * std::exp2 (curveAt (points, hz));
            level.values[i] = std::pow (10.0, s.brightness * std::log2 (hz / 500) * 0.1);
        }
    }

    const RoomSpace& space;
    double volume, surface;
    double mixingSeconds;                               // after which no single reflection is worked out any more
    Octaves time, level;                                // seconds to fall by 60 dB, and power

    double hitsPerSecond() const                        { return speedOfSound * surface / (4 * volume); }
    double powerAt (int octave, double seconds) const   { return level.values[(std::size_t) octave] * std::pow (10.0, -6 * seconds / time.values[(std::size_t) octave]); }
    double specularShare (double seconds) const         { return std::pow (1 - space.scatter, hitsPerSecond() * seconds) * fade (seconds); }
    double fade (double seconds) const                  { return seconds >= mixingSeconds ? 0.0 : 0.5 + 0.5 * std::cos (pi * seconds / mixingSeconds); }
};

double distanceOf (const Point& a, const Point& b)      { return std::hypot (a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

/** Writes a click that lies between two samples. */
void addClick (std::vector<float>& to, double position, double gain)
{
    constexpr int reach = 8;
    const int first = (int) std::ceil (position) - reach;
    for (int i = std::max (0, first); i < first + 2 * reach && i < (int) to.size(); ++i)
    {
        const double x = i - position, window = std::cos (0.5 * pi * x / reach);
        to[(std::size_t) i] += (float) (gain * window * window * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x)));
    }
}

/** The reflections on the way from one source to one microphone that looks to one side. */
struct Reflections
{
    const Box& box;
    Point source, microphone;
    double side;                                        // -1 looks left, 1 right
    double start;                                       // seconds of silence that are left out

    std::array<std::vector<float>, numOctaves> clicks {};

    void collect()
    {
        for (auto& c : clicks) c.assign ((std::size_t) (box.mixingSeconds * rate) + 32, 0.0f);
        const double reach = (start + box.mixingSeconds) * speedOfSound;
        std::array<int, 3> most;
        for (std::size_t i = 0; i < 3; ++i) most[i] = (int) std::ceil (reach / (2 * box.space.meters[i]));

        for (int x = -most[0]; x <= most[0]; ++x)
            for (int y = -most[1]; y <= most[1]; ++y)
                for (int z = -most[2]; z <= most[2]; ++z)
                    for (int flips = 0; flips < 8; ++flips) add ({ x, y, z }, flips);
    }

    void add (std::array<int, 3> cell, int flips)
    {
        Point image;
        int hits = 0;
        for (std::size_t i = 0; i < 3; ++i)
        {
            const bool isFlipped = (flips >> i & 1) != 0;
            image[i] = 2 * cell[i] * box.space.meters[i] + (isFlipped ? -source[i] : source[i]);
            hits += std::abs (2 * cell[i] - (isFlipped ? 1 : 0));
        }

        const double distance = distanceOf (image, microphone), seconds = distance / speedOfSound - start;
        if (hits == 0 || seconds < 0 || seconds >= box.mixingSeconds) return;       // the direct sound is what the reverb is added to

        // Half open and half looking to the side, like a pair of microphones on one stand.
        const double toward = side * (image[1] - microphone[1]) / distance, pattern = 0.6 + 0.4 * toward;
        const double gain = pattern / distance * std::pow (1 - box.space.scatter, 0.5 * hits) * std::sqrt (box.fade (seconds));
        for (std::size_t octave = 0; octave < numOctaves; ++octave)
            addClick (clicks[octave], seconds * rate, gain * std::sqrt (box.powerAt ((int) octave, seconds)));
    }

    void addTo (std::vector<float>& path) const
    {
        const int size = transformSize (clicks[0].size() * 2);
        Fft fft (size);
        AlignedVector time ((std::size_t) size), spectrum (time.size()), sum (time.size());

        for (int octave = 0; octave < numOctaves; ++octave)
        {
            std::fill (time.begin(), time.end(), 0.0f);
            std::copy (clicks[(std::size_t) octave].begin(), clicks[(std::size_t) octave].end(), time.begin());
            fft.forward (time.data(), spectrum.data());
            for (std::size_t i = 2; i < time.size(); ++i)
            {
                // Below the lowest note a room only holds still air.
                const double hz = (double) (i / 2) * rate / size, square = hz * hz;
                sum[i] += (float) (octaveGain (octave, hz) * square / (square + 625)) * spectrum[i];
            }
        }

        fft.inverse (sum.data(), time.data());
        for (std::size_t i = 0; i < std::min (path.size(), time.size() / 2); ++i) path[i] += time[i];
    }
};
}

ImpulsePtr makeRoom (const RoomSpace& space, unsigned seed)
{
    const Box box (space);
    const auto [length, width, height] = space.meters;
    const double longest = *std::max_element (box.time.values.begin(), box.time.values.end());
    const auto numFrames = (std::size_t) ((longest * 1.4 + space.swell) * rate);

    // Nothing stands in the exact middle, where reflections from both sides would fall together.
    const double x = length * (0.5 - 0.5 * space.distance) * 0.93, y = width * 0.47, ear = 0.5 * space.microphones, apart = 0.5 * space.spread * width;
    const std::array<Point, 2> sources { { { x, y - apart, 0.43 * height }, { x * 1.04, y + apart, 0.41 * height } } };
    const std::array<Point, 2> microphones { { { x + space.distance * length, y - ear, 0.52 * height }, { x + space.distance * length, y + ear, 0.52 * height } } };
    const double start = 0.98 * std::min (distanceOf (sources[0], microphones[0]), distanceOf (sources[1], microphones[1])) / speedOfSound;

    // Two microphones hear the same low notes, because the waves are longer than the space between them.
    const auto likeness = [] (double meters)
    {
        Octaves result;
        for (std::size_t i = 0; i < numOctaves; ++i)
        {
            const double turn = twoPi * centerOf ((int) i) * meters / speedOfSound;
            result.values[i] = turn < pi ? std::sin (turn) / turn : 0.0;
        }
        return result;
    };

    // What a microphone of this kind hears of a sound that comes from everywhere.
    constexpr double patternPower = 0.6 * 0.6 + 0.4 * 0.4 / 3;
    const double density = 4 * pi * speedOfSound / (box.volume * rate) * patternPower;

    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;
    using P = ConvolutionKernel;

    for (auto [path, from, to] : { std::array { (int) P::leftToLeft, 0, 0 }, { (int) P::leftToRight, 0, 1 }, { (int) P::rightToRight, 1, 1 }, { (int) P::rightToLeft, 1, 0 } })
    {
        auto& response = result->paths[(std::size_t) path];
        response.assign (numFrames, 0.0f);

        if (space.swell == 0)
        {
            Reflections reflections { box, sources[(std::size_t) from], microphones[(std::size_t) to], to == 0 ? -1.0 : 1.0, start };
            reflections.collect();
            reflections.addTo (response);
        }

        NoiseField noise;
        noise.seed = seed * 16 + (unsigned) (from * 2 + to);
        noise.otherSeed = seed * 16 + 8 + (unsigned) from;
        noise.shared = likeness (space.microphones);
        for (auto& share : noise.shared.values) share = std::sqrt (std::max (0.0, share));
        noise.power = [&] (int octave, double seconds)
        {
            const double risen = space.swell > 0 ? std::pow (std::min (1.0, seconds / space.swell), 3) * std::pow (10.0, 6 * std::min (seconds, space.swell) / box.time.values[(std::size_t) octave])
                                                 : 1 - box.specularShare (seconds);
            return density * risen * box.powerAt (octave, seconds);
        };
        addNoise (response, rate, noise);
    }

    return result;
}
}
