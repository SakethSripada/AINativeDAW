#include "DrumRecipe.h"
#include "dsp/core/Math.h"
#include <algorithm>

namespace daw::dsp::drum
{
namespace
{
/** Skin tension falls as the drum settles, so the pitch drops fast and then a little more. */
Recipe kick (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 50.0, 1.0 * s.body, 0.42 * s.length };
    r.partials[1] = { 101.0, 0.10 * s.body, 0.09 * s.length };
    r.sweeps = { { { 40.0 * s.snap, 0.0045 }, { 15.0 * std::sqrt (s.snap), 0.030 } } };
    r.hold = 0.030;
    r.noises[0] = { .gain = 0.90 * s.snap * s.noise, .decay = 0.010, .lowCut = 1400, .highCut = 6500 };
    r.driveDb = 5.0;
    r.gain = 0.62;
    return r;
}

/** The bass drum of an old drum machine: next to no click, and a hum that takes its time. */
Recipe boomKick (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 50.0, 1.0 * s.body, 1.15 * s.length };
    r.sweeps = { { { 22.0 * s.snap, 0.0035 }, { 3.0 * s.snap, 0.022 } } };
    r.hold = 0.015;
    r.noises[0] = { .gain = 0.16 * s.snap * s.noise, .decay = 0.006, .lowCut = 700, .highCut = 3200 };
    r.driveDb = 2.0;
    r.gain = 0.66;
    return r;
}

/** Falls from high up, slowly enough to be heard as the punch, over a skin with overtones. */
Recipe punchKick (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 56.1, 1.0 * s.body, 0.30 * s.length };
    r.partials[1] = { 168.3, 0.16 * s.body, 0.13 * s.length };
    r.partials[2] = { 280.5, 0.07 * s.body, 0.07 * s.length };
    r.sweeps = { { { 16.0 * s.snap, 0.006 }, { 17.0 * std::sqrt (s.snap), 0.021 } } };
    r.hold = 0.045;
    r.noises[0] = { .gain = 0.55 * s.snap * s.noise, .decay = 0.018, .lowCut = 2600, .highCut = 12000 };
    r.driveDb = 9.0;
    r.gain = 0.58;
    return r;
}

/** A beater on a real skin: hardly any fall, the shell around it, and the slap of the felt. */
Recipe acousticKick (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 63.0, 0.80 * s.body, 0.33 * s.length };
    r.partials[1] = { 100.0, 0.42 * s.body, 0.19 * s.length };
    r.partials[2] = { 148.0, 0.20 * s.body, 0.085 * s.length };
    r.partials[3] = { 231.0, 0.10 * s.body, 0.050 * s.length };
    r.sweeps = { { { 5.0 * s.snap, 0.008 }, { 1.5, 0.045 } } };
    r.noises[0] = { .gain = 1.00 * s.snap * s.noise, .decay = 0.020, .lowCut = 1900, .lowCutQ = 1.6, .highCut = 5200 };
    r.noises[1] = { .gain = 0.55 * s.noise, .decay = 0.085 * s.length, .lowCut = 120, .highCut = 700 };
    r.driveDb = 3.0;
    r.gain = 0.55;
    return r;
}

/** The two lowest modes of the skin, and the wires under it. */
Recipe snare (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 186.0, 0.62 * s.body, 0.15 * s.length };
    r.partials[1] = { 331.0, 0.34 * s.body, 0.085 * s.length };
    r.sweeps = { { { 14.0 * s.snap, 0.006 }, { 2.5, 0.040 } } };
    r.noises[0] = { .gain = 0.95 * s.noise, .decay = 0.21 * s.length, .lowCut = 1700, .lowCutQ = 0.9, .highCut = 11000 };
    r.noises[1] = { .gain = 0.85 * s.snap * s.noise, .decay = 0.022, .lowCut = 2600, .highCut = 15000 };
    r.driveDb = 4.0;
    r.gain = 0.52;
    return r;
}

/** Two steady tones under a thin, even hiss, as circuits make it. */
Recipe machineSnare (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 178.0, 0.70 * s.body, 0.17 * s.length, false };
    r.partials[1] = { 335.0, 0.42 * s.body, 0.11 * s.length, false };
    r.noises[0] = { .gain = 0.85 * s.noise, .decay = 0.30 * s.length, .lowCut = 4200, .highCut = 14000 };
    r.noises[1] = { .gain = 0.45 * s.snap * s.noise, .decay = 0.008, .lowCut = 1200, .highCut = 9000 };
    r.driveDb = 2.0;
    r.gain = 0.52;
    return r;
}

/** Tuned high and hit on the edge, so that the skin rings and the wires stop at once. */
Recipe crackSnare (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 262.0, 0.50 * s.body, 0.13 * s.length };
    r.partials[1] = { 438.0, 0.40 * s.body, 0.17 * s.length };
    r.partials[2] = { 712.0, 0.26 * s.body, 0.12 * s.length };
    r.partials[3] = { 1080.0, 0.16 * s.body, 0.07 * s.length };
    r.sweeps = { { { 10.0 * s.snap, 0.004 }, { 1.0, 0.030 } } };
    r.noises[0] = { .gain = 0.95 * s.noise, .decay = 0.12 * s.length, .lowCut = 1100, .highCut = 8000 };
    r.noises[1] = { .gain = 1.10 * s.snap * s.noise, .decay = 0.014, .lowCut = 3200, .highCut = 16000 };
    r.driveDb = 7.0;
    r.gain = 0.48;
    return r;
}

/** Slack and deep, with wires that rattle on after the hit. */
Recipe looseSnare (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 142.0, 0.66 * s.body, 0.16 * s.length };
    r.partials[1] = { 226.0, 0.32 * s.body, 0.12 * s.length };
    r.partials[2] = { 318.0, 0.16 * s.body, 0.07 * s.length };
    r.sweeps = { { { 6.0 * s.snap, 0.009 }, { 2.0, 0.050 } } };
    r.noises[0] = { .gain = 0.95 * s.noise, .decay = 0.33 * s.length, .lowCut = 620, .highCut = 5200, .rise = 0.003 };
    r.noises[1] = { .gain = 0.70 * s.snap * s.noise, .decay = 0.030, .lowCut = 1500, .highCut = 9000 };
    r.driveDb = 3.0;
    r.gain = 0.54;
    return r;
}

/** Several hands that don't land together, then the room. */
Recipe clap (const Shape& s)
{
    Recipe r;
    r.noises[0] = { .gain = 1.5 * s.snap * s.noise, .decay = 0.055 * s.length, .lowCut = 1000, .lowCutQ = 1.1, .highCut = 9500,
                    .strikes = 4, .spacing = 0.0095 };
    r.noises[1] = { .gain = 1.25 * s.body, .decay = 0.24 * s.length, .lowCut = 1050, .lowCutQ = 2.2, .highCut = 3600,
                    .strikes = 2, .spacing = 0.0285 };
    r.driveDb = 5.0;
    r.gain = 0.50;
    return r;
}

/** A crowd in a hall: fewer strikes that are further apart, and a long, low answer from the walls. */
Recipe bigClap (const Shape& s)
{
    Recipe r;
    r.noises[0] = { .gain = 1.4 * s.snap * s.noise, .decay = 0.070 * s.length, .lowCut = 780, .lowCutQ = 0.9, .highCut = 6500,
                    .strikes = 3, .spacing = 0.0165 };
    r.noises[1] = { .gain = 1.05 * s.body, .decay = 0.55 * s.length, .lowCut = 620, .lowCutQ = 1.4, .highCut = 2600, .rise = 0.012 };
    r.driveDb = 5.0;
    r.gain = 0.52;
    return r;
}

/** One finger on a palm. The hollow of the hand gives it a pitch. */
Recipe fingerSnap (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 1760.0, 0.30 * s.body, 0.030 * s.length, false };
    r.noises[0] = { .gain = 1.00 * s.snap * s.noise, .decay = 0.050 * s.length, .lowCut = 1700, .lowCutQ = 3.0, .highCut = 3800, .highCutQ = 1.4,
                    .strikes = 2, .spacing = 0.012 };
    r.noises[1] = { .gain = 0.42 * s.noise, .decay = 0.16 * s.length, .lowCut = 1500, .highCut = 4500 };
    r.driveDb = 5.0;
    r.gain = 0.44;
    return r;
}

/** Six squares at the pitches that the most copied hi-hat of all uses. */
Recipe hat (const Shape& s, double decay)
{
    Recipe r;
    r.metal = { .gain = 0.95 * s.body, .decay = decay * s.length, .strike = 0.45 * s.snap, .lowCut = 7600, .highCut = 16000, .numSquares = 6,
                .hz = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 } };
    r.noises[0] = { .gain = 0.50 * s.noise, .decay = 0.85 * decay * s.length, .lowCut = 8200, .highCut = 17000 };
    r.noises[1] = { .gain = 0.35 * s.snap * s.noise, .decay = 0.010, .lowCut = 5200, .highCut = 14000 };
    r.driveDb = 2.0;
    r.gain = 0.42;
    return r;
}

/** Nothing but air: a smooth hiss with no metal in it. */
Recipe noiseHat (const Shape& s, double decay)
{
    Recipe r;
    r.noises[0] = { .gain = 1.10 * s.noise, .decay = decay * s.length, .lowCut = 9500, .lowCutQ = 1.1, .highCut = 19000 };
    r.noises[1] = { .gain = 0.90 * s.snap * s.body, .decay = 0.35 * decay * s.length, .lowCut = 6200, .lowCutQ = 1.4, .highCut = 10500 };
    r.driveDb = 2.0;
    r.gain = 0.24;
    return r;
}

/** Heavy cymbals: lower squares that are let through further down, so that they can be heard one by one. */
Recipe ringingHat (const Shape& s, double decay)
{
    Recipe r;
    r.metal = { .gain = 1.00 * s.body, .decay = decay * s.length, .strike = 0.8 * s.snap, .lowCut = 3300, .highCut = 9500, .numSquares = 6,
                .hz = { 317.0, 465.2, 583.7, 811.4, 1046.9, 1377.1 } };
    r.noises[0] = { .gain = 0.28 * s.noise, .decay = 0.6 * decay * s.length, .lowCut = 5200, .highCut = 12000 };
    r.driveDb = 3.0;
    r.gain = 0.36;
    return r;
}

/** Grains that are thrown forward and caught, so nothing in it starts at once. */
Recipe shaker (const Shape& s)
{
    Recipe r;
    r.noises[0] = { .gain = 1.10 * s.noise, .decay = 0.075 * s.length, .lowCut = 5200, .lowCutQ = 1.2, .highCut = 12500,
                    .strikes = 2, .spacing = 0.030, .rise = 0.022 };
    r.noises[1] = { .gain = 0.55 * s.snap * s.body, .decay = 0.030 * s.length, .lowCut = 3000, .highCut = 7500, .rise = 0.006 };
    r.driveDb = 1.0;
    r.gain = 0.42;
    return r;
}

/** Small pairs of discs that go on jingling. */
Recipe tambourine (const Shape& s)
{
    Recipe r;
    r.metal = { .gain = 0.95 * s.body, .decay = 0.26 * s.length, .strike = 1.2 * s.snap, .lowCut = 6400, .highCut = 15000, .numSquares = 6,
                .hz = { 1187.0, 1433.0, 1721.0, 2089.0, 2467.0, 2903.0 } };
    r.noises[0] = { .gain = 0.60 * s.noise, .decay = 0.11 * s.length, .lowCut = 5600, .highCut = 14000, .strikes = 3, .spacing = 0.019 };
    r.driveDb = 2.0;
    r.gain = 0.36;
    return r;
}

/** The stick on the bow of the cymbal, above a wash that stays behind it. */
Recipe ride (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 2930.0, 0.16 * s.body, 0.70 * s.length, false };
    r.partials[1] = { 4210.0, 0.13 * s.body, 0.50 * s.length, false };
    r.partials[2] = { 5570.0, 0.09 * s.body, 0.32 * s.length, false };
    r.metal = { .gain = 0.42 * s.body, .decay = 1.70 * s.length, .strike = 1.8 * s.snap, .lowCut = 4600, .highCut = 11500, .numSquares = 6,
                .hz = { 243.0, 387.3, 521.9, 688.1, 931.7, 1213.3 } };
    r.noises[0] = { .gain = 0.15 * s.noise, .decay = 1.10 * s.length, .lowCut = 6000, .highCut = 13000 };
    r.noises[1] = { .gain = 0.45 * s.snap * s.noise, .decay = 0.007, .lowCut = 3500, .highCut = 12000 };
    r.driveDb = 1.0;
    r.gain = 0.40;
    return r;
}

/** Opens a moment after the stick has hit it, then takes its time. */
Recipe crash (const Shape& s)
{
    Recipe r;
    r.metal = { .gain = 0.55 * s.body, .decay = 1.90 * s.length, .strike = 0.7 * s.snap, .lowCut = 3000, .highCut = 13500, .numSquares = 6,
                .hz = { 211.7, 343.1, 497.3, 659.9, 877.7, 1129.3 } };
    r.noises[0] = { .gain = 0.62 * s.noise, .decay = 2.10 * s.length, .lowCut = 3800, .highCut = 16000, .rise = 0.010 };
    r.noises[1] = { .gain = 0.70 * s.snap * s.noise, .decay = 0.050, .lowCut = 1500, .highCut = 9000 };
    r.driveDb = 2.0;
    r.gain = 0.42;
    return r;
}

/** Wood on metal: three short tones and hardly any noise. */
Recipe rim (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 468.0, 0.55 * s.body, 0.045 * s.length, false };
    r.partials[1] = { 1690.0, 0.75 * s.body, 0.036 * s.length, false };
    r.partials[2] = { 2470.0, 0.35 * s.body, 0.020 * s.length, false };
    r.noises[0] = { .gain = 0.7 * s.snap * s.noise, .decay = 0.006, .lowCut = 2000, .highCut = 9000 };
    r.driveDb = 8.0;
    r.gain = 0.44;
    return r;
}

Recipe tom (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 98.0, 0.95 * s.body, 0.52 * s.length };
    r.partials[1] = { 156.0, 0.30 * s.body, 0.22 * s.length };
    r.partials[2] = { 223.0, 0.14 * s.body, 0.11 * s.length };
    r.sweeps = { { { 9.0 * s.snap, 0.010 }, { 5.0, 0.060 } } };
    r.noises[0] = { .gain = 0.22 * s.snap * s.noise, .decay = 0.018, .lowCut = 900, .highCut = 5000 };
    r.noises[1] = { .gain = 0.05 * s.noise, .decay = 0.16 * s.length, .lowCut = 300, .highCut = 2200 };
    r.driveDb = 3.0;
    r.gain = 0.60;
    return r;
}

/** Between a conga and a block of wood. */
Recipe perc (const Shape& s)
{
    Recipe r;
    r.partials[0] = { 392.0, 0.85 * s.body, 0.150 * s.length };
    r.partials[1] = { 815.0, 0.30 * s.body, 0.070 * s.length };
    r.partials[2] = { 1303.0, 0.20 * s.body, 0.040 * s.length };
    r.sweeps = { { { 7.0 * s.snap, 0.005 }, { 0.8, 0.030 } } };
    r.noises[0] = { .gain = 0.45 * s.snap * s.noise, .decay = 0.009, .lowCut = 1500, .highCut = 8000 };
    r.driveDb = 3.0;
    r.gain = 0.44;
    return r;
}

Recipe cowbell (const Shape& s)
{
    Recipe r;
    r.metal = { .gain = 0.9 * s.body, .decay = 0.38 * s.length, .strike = 1.6 * s.snap, .lowCut = 480, .highCut = 3400, .numSquares = 2,
                .hz = { 540.0, 800.0 } };
    r.noises[0] = { .gain = 0.18 * s.snap * s.noise, .decay = 0.008, .lowCut = 2500, .highCut = 9000 };
    r.driveDb = 3.0;
    r.gain = 0.22;
    return r;
}

Recipe basic (Model model, const Shape& shape)
{
    switch (model)
    {
        case Model::kick:               break;
        case Model::snare:              return snare (shape);
        case Model::clap:               return clap (shape);
        case Model::closedHat:          return hat (shape, 0.12);
        case Model::openHat:            return hat (shape, 0.55);
        case Model::rim:                return rim (shape);
        case Model::tom:                return tom (shape);
        case Model::perc:               return perc (shape);
        case Model::cowbell:            return cowbell (shape);
        case Model::boomKick:           return boomKick (shape);
        case Model::punchKick:          return punchKick (shape);
        case Model::acousticKick:       return acousticKick (shape);
        case Model::machineSnare:       return machineSnare (shape);
        case Model::crackSnare:         return crackSnare (shape);
        case Model::looseSnare:         return looseSnare (shape);
        case Model::bigClap:            return bigClap (shape);
        case Model::snap:               return fingerSnap (shape);
        case Model::noiseClosedHat:     return noiseHat (shape, 0.10);
        case Model::noiseOpenHat:       return noiseHat (shape, 0.50);
        case Model::ringingClosedHat:   return ringingHat (shape, 0.14);
        case Model::ringingOpenHat:     return ringingHat (shape, 0.70);
        case Model::shaker:             return shaker (shape);
        case Model::tambourine:         return tambourine (shape);
        case Model::ride:               return ride (shape);
        case Model::crash:              return crash (shape);
    }

    return kick (shape);
}
}

Recipe makeRecipe (Model model, const Shape& shape)
{
    auto r = basic (model, shape);
    const double filterRatio = std::exp2 (shape.brightness);

    for (auto& n : r.noises)
    {
        n.lowCut *= std::sqrt (filterRatio);
        n.highCut *= filterRatio;
    }

    r.metal.lowCut *= std::sqrt (filterRatio);
    r.metal.highCut *= filterRatio;

    // Skins have no filter to open. Their upper modes are what makes them bright.
    for (std::size_t i = 1; i < r.partials.size(); ++i)
        r.partials[i].gain *= filterRatio;

    // Distortion makes a drum denser, and so louder at the same peak.
    r.driveDb += shape.driveDb;
    r.gain *= std::pow (10.0, -0.008 * shape.driveDb);
    return r;
}

double secondsUntilSilent (const Recipe& r)
{
    // A decay is the time for 60 dB, and gains start on either side of 0 dB.
    const auto ring = [] (double gain, double decay) { return gain > silence ? decay * std::log10 (gain / silence) / 3.0 : 0.0; };
    double longest = ring (r.metal.gain, r.metal.decay);

    for (auto& p : r.partials)
        longest = std::max (longest, r.hold + ring (p.gain, p.decay));

    for (auto& n : r.noises)
        longest = std::max (longest, (n.strikes - 1) * n.spacing + 3.0 * n.rise + ring (n.gain, n.decay));

    return longest;
}
}
