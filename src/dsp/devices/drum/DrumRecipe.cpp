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
        case Model::kick:       break;
        case Model::snare:      return snare (shape);
        case Model::clap:       return clap (shape);
        case Model::closedHat:  return hat (shape, 0.12);
        case Model::openHat:    return hat (shape, 0.55);
        case Model::rim:        return rim (shape);
        case Model::tom:        return tom (shape);
        case Model::perc:       return perc (shape);
        case Model::cowbell:    return cowbell (shape);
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
        longest = std::max (longest, (n.strikes - 1) * n.spacing + ring (n.gain, n.decay));

    return longest;
}
}
