#pragma once

#include "DrumParameters.h"

namespace daw::dsp::drum
{
/** What one hit is made of. DrumVoice plays any recipe, so a drum is only numbers. All
    decays are the time to fall by 60 dB. */
struct Recipe
{
    /** A sine that dies away. */
    struct Partial
    {
        double hz = 0, gain = 0, decay = 0;
        bool sweeps = true;                     // whether it follows the fall in pitch
    };

    /** Filtered hiss, struck once or several times. */
    struct Noise
    {
        double gain = 0, decay = 0;
        double lowCut = 20, lowCutQ = 0.7071, highCut = 20000, highCutQ = 0.7071;
        int strikes = 1;                        // the last one has the decay, the others are short
        double spacing = 0;                     // seconds between strikes
        double rise = 0;                        // seconds until a strike is there; none for what is hit
    };

    /** Square waves at unrelated pitches, which the ear takes for metal. */
    struct Metal
    {
        double gain = 0, decay = 0;
        double strike = 0;                      // how much louder it starts, for a few milliseconds
        double lowCut = 20, highCut = 20000;
        int numSquares = 0;
        std::array<double, 6> hz {};
    };

    /** The pitch starts this far above the note. */
    struct Sweep { double semitones = 0, seconds = 0.01; };

    std::array<Partial, 4> partials {};
    std::array<Noise, 2> noises {};
    Metal metal;
    std::array<Sweep, 2> sweeps {};
    double hold = 0;                            // how long the partials wait before they decay
    double phase = 0;                           // in turns
    double driveDb = 0;
    double gain = 1;
};

/** The settings that shape a hit, with 1 as the natural amount. */
struct Shape
{
    double length = 1, snap = 1, body = 1, noise = 1;
    double brightness = 0;                      // octaves
    double driveDb = 0;
};

Recipe makeRecipe (Model, const Shape&);

/** What is quieter than this counts as silent: -94 dB. */
inline constexpr double silence = 2.0e-5;

/** How long a hit takes from its start until every part of it is silent. */
double secondsUntilSilent (const Recipe&);
}
