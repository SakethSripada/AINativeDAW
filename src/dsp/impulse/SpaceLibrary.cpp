#include "SpaceLibrary.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/impulse/BodySpace.h"
#include "dsp/impulse/PlateSpace.h"
#include "dsp/impulse/RoomSpace.h"

namespace daw::dsp
{
namespace
{
double falling (double seconds, double toFall)      { return std::pow (10.0, -6 * seconds / toFall); }

RingingBody metalTank()
{
    RingingBody body;
    Random random (5);
    for (int i = 0; i < 150; ++i)
    {
        const double place = (i + (double) random.unipolar()) / 150.0, hz = 90 * std::pow (70.0, place);
        body.modes.push_back ({ hz, -7 * place + 4 * random.bipolar(), 5.5 * std::pow (0.22, place) });
    }
    body.wash = 0.25;
    return body;
}

RingingBody glassBowls()
{
    RingingBody body;
    for (const double note : { 523.25, 622.25, 783.99, 932.33, 1174.66 })
        for (const auto [ratio, db, seconds] : { std::array { 1.0, 0.0, 4.5 }, { 2.71, -7.0, 2.8 }, { 5.15, -13.0, 1.5 }, { 8.43, -19.0, 0.8 } })
        {
            body.modes.push_back ({ note * ratio, db, seconds });
            body.modes.push_back ({ note * ratio * 1.0023, db - 2, seconds * 0.9 });
        }
    body.riseSeconds = 0.01;
    body.wash = 0.06;
    return body;
}

RingingBody openStrings()
{
    RingingBody body;
    for (const double note : { 65.41, 98.0, 130.81, 146.83, 196.0, 220.0, 293.66, 329.63 })
        for (int partial = 1; partial <= 24 && note * partial < 7000; ++partial)
            body.modes.push_back ({ note * partial * std::sqrt (1 + 0.00015 * partial * partial), -3.2 * std::log2 (partial), 4.2 / (1 + 0.12 * partial) });
    body.riseSeconds = 0.004;
    body.wash = 0.05;
    return body;
}

NoiseCloud endlessFog()
{
    return { 9, [] (int octave, double t)
    {
        const double risen = std::min (1.0, t / 0.7);
        return risen * risen * falling (t, octave < 5 ? 11.0 : 11.0 - 1.7 * (octave - 4)) * std::pow (10.0, -0.35 * std::max (0, octave - 3));
    } };
}

NoiseCloud suddenStop()
{
    return { 0.32, [] (int octave, double t) { return t > 0.3 ? 0.0 : falling (t, 1.6) * std::pow (10.0, -0.1 * std::max (0, octave - 5)); } };
}

NoiseCloud fallingDrops()
{
    return { 3.2, [] (int octave, double t) { return octave < 3 ? 0.0 : falling (t, 3.4) * std::pow (10.0, -0.12 * std::abs (octave - 6)); }, {}, 34 };
}

NoiseCloud singingCave()
{
    return { 5, [] (int octave, double t) { return std::min (1.0, t / 0.05) * falling (t, octave < 6 ? 4.6 : 2.6); }, [] (double hz)
    {
        double db = hz < 120 ? 12 * std::log2 (hz / 120) : -3 * std::max (0.0, std::log2 (hz / 3000));
        for (const auto& [center, gain] : { std::pair { 390.0, 13.0 }, { 820.0, 12.0 }, { 2650.0, 10.0 } }) db += response::bell (hz, center, gain, 0.45);
        return db;
    } };
}

SpeakerBody speaker (int index)
{
    switch (index)
    {
        case 0:  return { { { 180, -50 }, { 330, -6 }, { 700, 0 }, { 3000, 0 }, { 3500, -8 }, { 4600, -60 } }, { { 1050, 5, 0.6 }, { 2300, 6, 0.4 } }, 0.004, 0.08 };
        case 1:  return { { { 120, -45 }, { 320, -8 }, { 600, 0 }, { 4000, -1 }, { 6500, -12 }, { 12000, -40 } }, { { 480, 7, 0.4 }, { 1450, -5, 0.5 }, { 2700, 8, 0.35 }, { 4200, 5, 0.3 } }, 0.011, 0.3 };
        case 2:  return { { { 80, -50 }, { 260, -18 }, { 550, -4 }, { 1200, 0 }, { 9000, 0 }, { 14000, -8 }, { 20000, -25 } }, { { 780, 6, 0.35 }, { 1900, -5, 0.6 }, { 3600, 6, 0.4 }, { 7200, 5, 0.3 } }, 0.007, 0.35 };
        case 3:  return { { { 200, -60 }, { 500, -14 }, { 900, 0 }, { 3000, 2 }, { 5000, -12 }, { 9000, -45 } }, { { 1150, 9, 0.3 }, { 1750, 8, 0.25 }, { 2600, 9, 0.25 } }, 0.05, 0.5 };
        case 4:  return { { { 60, -40 }, { 150, -8 }, { 300, 0 }, { 5000, -1 }, { 9000, -10 }, { 15000, -30 } }, { { 210, 5, 0.6 }, { 620, -4, 0.6 }, { 1500, 4, 0.5 }, { 3400, 5, 0.5 } }, 0.016, 0.45 };
        default: return { { { 28, -30 }, { 45, 4 }, { 90, 6 }, { 180, 1 }, { 1000, -3 }, { 8000, -3 }, { 13000, -12 }, { 20000, -30 } }, { { 72, 6, 0.4 }, { 135, -6, 0.5 }, { 340, 4, 0.5 }, { 2400, 4, 0.7 } }, 0.05, 0.6 };
    }
}

ImpulsePtr build (int index)
{
    const auto seed = (unsigned) index + 1;

    switch (index)
    {
        case 0:  return makeRoom ({ { 2.1, 1.7, 2.3 }, 0.16, { 1.4, 1, 0.7, 0.45 }, 0.35, 0.3, 0.3, 0.15, -0.5 }, seed);
        case 1:  return makeRoom ({ { 3.2, 2.3, 2.5 }, 1.1, { 0.9, 1, 0.9, 0.5 }, 0.1, 0.4, 0.4, 0.2, 1.0 }, seed);
        case 2:  return makeRoom ({ { 4.4, 3.6, 2.5 }, 0.36, { 1.6, 1, 0.75, 0.5 }, 0.4, 0.4, 0.4, 0.2, -1.0 }, seed);
        case 3:  return makeRoom ({ { 9.5, 6.8, 4.1 }, 0.7, { 1.1, 1, 0.9, 0.6 }, 0.35, 0.4, 0.4, 0.35, -0.7 }, seed);
        case 4:  return makeRoom ({ { 11, 8.2, 5.2 }, 1.25, { 1.0, 1, 0.95, 0.65 }, 0.2, 0.25, 0.3, 1.2, 0.4 }, seed);
        case 5:  return makeRoom ({ { 4.6, 3.1, 14 }, 2.6, { 0.9, 1, 0.8, 0.4 }, 0.08, 0.3, 0.3, 0.4, 0.3 }, seed);
        case 6:  return makeRoom ({ { 21, 13, 9 }, 1.5, { 1.1, 1, 0.8, 0.45 }, 0.3, 0.4, 0.35, 0.5, -0.8 }, seed);
        case 7:  return makeRoom ({ { 42, 24, 17 }, 2.3, { 1.25, 1, 0.75, 0.35 }, 0.35, 0.4, 0.35, 0.8, -1.1 }, seed);
        case 8:  return makeRoom ({ { 34, 16, 14 }, 3.6, { 1.0, 1, 0.65, 0.28 }, 0.25, 0.45, 0.3, 0.6, -1.0 }, seed);
        case 9:  return makeRoom ({ { 95, 34, 30 }, 6.8, { 1.15, 1, 0.55, 0.2 }, 0.3, 0.4, 0.3, 1.0, -1.6 }, seed);
        case 10: return makeRoom ({ { 55, 38, 11 }, 3.1, { 1.5, 1, 0.7, 0.3 }, 0.12, 0.3, 0.3, 2.0, -0.6 }, seed);
        case 11: return makePlate ({ 2.0, 1.0, 0.77, 3.4, 1.7, 0.6 }, seed);
        case 12: return makePlate ({ 2.2, 1.1, 0.8, 4.2, 0.8, -1.8 }, seed);
        case 13: return makePlate ({ 0.42, 0.33, 0.08, 1.7, 0.75, 0.2 }, seed);
        case 14: return makeSprings ({ { 0.027, 0.034, 0.030 }, 4900, 1.5, 0.25, 0.12 }, seed);
        case 15: return makeSprings ({ { 0.043, 0.052, 0.047 }, 4100, 3.2, 0.3, 0.15 }, seed);
        case 16: return makeSprings ({ { 0.061, 0.078, 0.069 }, 2900, 2.6, 0.9, 0.2 }, seed);
        case 23: return makeRinging (metalTank(), seed);
        case 24: return makeRinging (glassBowls(), seed);
        case 25: return makeRinging (openStrings(), seed);
        case 26: return makeCloud (endlessFog(), seed);
        case 27: return makeCloud (suddenStop(), seed);
        case 28: return makeCloud (fallingDrops(), seed);
        case 29: return makeCloud (singingCave(), seed);
        default: return makeSpeaker (speaker (index - 17), seed);
    }
}
}

const SpaceLibrary& SpaceLibrary::shared()
{
    static const SpaceLibrary instance;
    return instance;
}

ImpulsePtr SpaceLibrary::space (int index) const
{
    auto& entry = entries[(std::size_t) index];
    std::call_once (entry.once, [&] { entry.impulse = build (index); });
    return entry.impulse;
}
}
