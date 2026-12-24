#include "BodySpace.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include <complex>

namespace daw::dsp
{
using namespace response;

namespace
{
constexpr double rate = 48000;

double energyOf (const std::vector<float>& x)
{
    double sum = 0;
    for (const float v : x) sum += (double) v * v;
    return sum;
}

/** Chance makes one side stronger than the other. This makes them equal, and what crosses over a share of that. */
void balance (Impulse& impulse, double cross)
{
    const double wanted = energyOf (impulse.paths[0]);
    for (std::size_t path = 1; path < impulse.paths.size(); ++path)
    {
        const double gain = std::sqrt (wanted * (path >= 2 ? cross : 1.0) / std::max (1.0e-12, energyOf (impulse.paths[path])));
        for (auto& x : impulse.paths[path]) x *= (float) gain;
    }
}

/** Puts a filter on a response, which gets longer by the filter's length. */
std::vector<float> filtered (const std::vector<float>& input, const std::vector<float>& filter)
{
    const int size = transformSize (input.size() + filter.size());
    Fft fft (size);
    AlignedVector time ((std::size_t) size), a (time.size()), b (time.size()), sum (time.size());
    std::copy (input.begin(), input.end(), time.begin());
    fft.forwardUnordered (time.data(), a.data());
    std::fill (time.begin(), time.end(), 0.0f);
    std::copy (filter.begin(), filter.end(), time.begin());
    fft.forwardUnordered (time.data(), b.data());
    fft.multiplyAdd (a.data(), b.data(), sum.data());
    fft.inverseUnordered (sum.data(), time.data());
    return { time.begin(), time.begin() + (std::ptrdiff_t) (input.size() + filter.size()) };
}
}

ImpulsePtr makeSpeaker (const SpeakerBody& body, unsigned seed)
{
    const auto cone = minimumPhase (8192, rate, [&] (double hz)
    {
        double db = curveAt (body.curve, hz);
        for (auto& r : body.rings) db += bell (hz, r.hz, r.db, r.octaves);
        return db;
    });

    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;

    for (const std::size_t side : { 0u, 1u })
    {
        // The box around it answers a little later and a little differently on each side.
        std::vector<float> box ((std::size_t) (body.boxSeconds * 1.5 * rate) + 1);
        Random random (seed * 4 + (unsigned) side);
        for (auto i = (std::size_t) (0.0004 * rate); i < box.size(); ++i)
            if (random.unipolar() < 0.12f) box[i] = random.bipolar() * (float) std::pow (10.0, -3 * (double) i / (body.boxSeconds * rate));

        const double level = std::sqrt (body.boxLevel / std::max (1.0e-9, energyOf (box)));
        for (auto& x : box) x *= (float) level;
        box[0] = 1;
        result->paths[side] = filtered (box, cone);
        result->paths[side].resize (cone.size() / 2);
    }

    return result;
}

ImpulsePtr makeRinging (const RingingBody& body, unsigned seed)
{
    double longest = 0;
    for (auto& m : body.modes) longest = std::max (longest, m.seconds);

    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;

    makePaths ([&] (std::size_t path)
    {
        // Each side sits elsewhere on the thing, so it hears every mode with another strength.
        Random random (seed * 16 + (unsigned) path);
        std::vector<double> sum ((std::size_t) (longest * 1.4 * rate));

        for (auto& mode : body.modes)
        {
            const double loud = 0.45 + 0.55 * std::abs (random.bipolar()), sign = random.unipolar() < 0.5f ? -1 : 1;
            const double strength = std::pow (10.0, mode.db / 20) * loud * sign;
            const double hz = mode.hz * (1 + 0.0006 * random.bipolar());
            if (hz >= rate * 0.45) continue;

            const auto turn = std::polar (std::pow (10.0, -3 / (mode.seconds * rate)), twoPi * hz / rate);
            std::complex<double> wave = strength * std::polar (1.0, twoPi * random.unipolar());       // a negative size isn't defined for polar()
            const auto length = std::min (sum.size(), (std::size_t) (mode.seconds * 1.4 * rate));
            for (std::size_t i = 0; i < length; ++i, wave *= turn) sum[i] += wave.imag();
        }

        auto& response = result->paths[path];
        response.assign (sum.begin(), sum.end());

        if (body.wash > 0)
        {
            NoiseField noise;
            noise.seed = noise.otherSeed = seed * 16 + 8 + (unsigned) path;
            noise.power = [start = energyOf (response) * body.wash * 13.8 / (longest * 0.6 * rate), longest] (int octave, double seconds)
            {
                return octave < 2 ? 0.0 : start * std::pow (10.0, -6 * seconds / (longest * 0.6));
            };
            addNoise (response, rate, noise);
        }

        const auto rise = (std::size_t) (body.riseSeconds * rate);
        for (std::size_t i = 0; i < std::min (rise, response.size()); ++i) response[i] *= 0.5f - 0.5f * (float) std::cos (pi * (double) i / (double) rise);
    });

    balance (*result, 0.4);
    return result;
}

ImpulsePtr makeCloud (const NoiseCloud& cloud, unsigned seed)
{
    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;
    const auto numFrames = (std::size_t) (cloud.seconds * rate);
    const auto filter = cloud.filter ? minimumPhase (4096, rate, cloud.filter) : std::vector<float> {};

    makePaths ([&] (std::size_t path)
    {
        std::vector<float> response (numFrames);
        NoiseField noise;
        noise.seed = noise.otherSeed = seed * 16 + (unsigned) path;
        noise.power = [&] (int octave, double seconds) { return cloud.power (octave, seconds); };
        addNoise (response, rate, noise);

        if (cloud.grainsPerSecond > 0)
        {
            // Lets short drops of the noise through, and silence between them.
            Random random (seed * 16 + 8 + (unsigned) path);
            std::vector<float> gate (numFrames);
            const auto count = (int) (cloud.grainsPerSecond * cloud.seconds);
            for (int g = 0; g < count; ++g)
            {
                const auto start = (std::size_t) (random.unipolar() * (float) numFrames);
                const double length = (0.004 + 0.03 * random.unipolar()) * rate;
                const float level = 0.3f + random.unipolar();
                for (std::size_t i = start; i < std::min (numFrames, start + (std::size_t) (length * 5)); ++i)
                {
                    const double at = (double) (i - start);
                    gate[i] += level * (float) (std::min (1.0, at / 40) * std::exp (-at / length));
                }
            }
            for (std::size_t i = 0; i < numFrames; ++i) response[i] *= gate[i];
        }

        result->paths[path] = filter.empty() ? response : filtered (response, filter);
    });

    balance (*result, 0.4);
    return result;
}
}
