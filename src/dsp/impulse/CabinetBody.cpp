#include "CabinetBody.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/impulse/ResponseMath.h"

namespace daw::dsp
{
using namespace response;

namespace
{
struct Speaker
{
    double resonanceHz, resonanceDb;                    // of the cone in its box
    double presenceHz, presenceDb;                      // where a paper cone is loudest
    double topHz;                                       // above which it falls steeply
    double backDb;                                      // what an open back takes away around 180 Hz
    double breakupDb;                                   // how uneven the cone gets once it bends
    double size;                                        // of the cone, compared with twelve inches
    unsigned seed;
};

constexpr std::array<Speaker, CabinetBody::numCabinets> speakers
{{
    { 145, 5, 2900, 7, 6200, -4, 4.0, 0.67, 3 },
    { 98, 4, 2700, 7, 5400, -5, 3.0, 1.00, 5 },
    { 92, 4, 2500, 6, 5200, -4, 2.5, 1.00, 7 },
    { 105, 5, 2300, 6, 4900, 0, 2.5, 1.00, 11 },
    { 85, 6, 1800, 3, 3900, 0, 2.0, 1.00, 13 },
    { 58, 4, 1500, 3, 4200, 0, 2.0, 0.83, 17 }
}};

constexpr double rate = 48000;
}

double CabinetBody::gainDb (const CabinetBody& c, double hz)
{
    const auto& s = speakers[(std::size_t) c.cabinet - 1];
    const double below = std::log2 (s.resonanceHz * 0.8 / hz), above = std::log2 (hz / s.topHz);

    double db = below > 0 ? -15 * below : 0;
    db += bell (hz, s.resonanceHz, s.resonanceDb * (1 - 0.6 * c.distance), 0.9) + bell (hz, 180, s.backDb, 1.4) + bell (hz, 420, -3, 1.6);
    db += bell (hz, s.presenceHz, s.presenceDb * (1 - 0.7 * c.position), 1.6);

    // The middle of a cone beams its highs forward. At the edge there are fewer, and they begin to fall sooner.
    db -= 10 * std::log10 (1 + std::pow (std::exp2 (above + 0.55 * c.position), 9));
    db -= 4 * c.position * std::max (0.0, std::log2 (hz / 1400)) * s.size;

    // Close up the lows are lifted. Further away the reflection from the floor cancels some notes and lifts others.
    db += 3 * (1 - c.distance) * std::max (0.0, std::min (1.0, std::log2 (400 / hz) / 2));
    db += 3 * c.distance * std::cos (twoPi * hz * 0.0021);

    if (hz > 700)
        for (int i = 0; i < 9; ++i)
        {
            const double center = 900 * std::pow (7.0, (i + 0.5 + 0.4 * Random::hash (s.seed, (std::uint64_t) i)) / 9) / s.size;
            db += bell (hz, center, s.breakupDb * (1 + 0.5 * c.position) * Random::hash (s.seed + 100, (std::uint64_t) i), 0.16);
        }

    return db;
}

ImpulsePtr makeCabinet (const CabinetBody& body, double spread)
{
    auto result = std::make_shared<Impulse>();
    result->sampleRate = rate;

    for (const std::size_t side : { 0u, 1u })
    {
        auto one = body;
        one.position = std::clamp (body.position + (side == 0 ? -0.35 : 0.35) * spread, 0.0, 1.0);
        auto& response = result->paths[side];
        response = minimumPhase (8192, rate, [&] (double hz) { return CabinetBody::gainDb (one, hz); });
        response.resize (4096);
        if (body.room <= 0) continue;

        double energy = 0;
        for (const float x : response) energy += (double) x * x;
        response.resize ((std::size_t) (0.4 * rate));

        NoiseField noise;
        noise.seed = 51 + (unsigned) side;
        noise.otherSeed = 53;
        noise.shared.values.fill (std::sqrt (1 - std::min (1.0, 0.3 + spread)));
        noise.power = [&, start = energy * body.room * body.room * 13.8 / (0.28 * rate)] (int octave, double seconds)
        {
            const double hz = centerOf (octave);
            return seconds < 0.004 ? 0.0 : start * std::pow (10.0, 0.1 * std::min (0.0, CabinetBody::gainDb (one, hz)) - 6 * seconds / (octave < 6 ? 0.28 : 0.18));
        };
        addNoise (response, rate, noise);
    }

    // The microphone at the edge hears less. Both sides are as loud, or the sound would lean over.
    const double gain = std::sqrt (loudness (result->paths[0]) / loudness (result->paths[1]));
    for (auto& x : result->paths[1]) x *= (float) gain;
    return result;
}
}
