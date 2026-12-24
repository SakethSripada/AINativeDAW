#pragma once

#include "dsp/spectral/Fft.h"
#include <array>
#include <functional>
#include <span>
#include <vector>

/** Making responses from what they should do at each frequency. Everything here allocates. */
namespace daw::dsp::response
{
using GainDb = std::function<double (double hz)>;

/** The response with this gain at each frequency that comes as early as possible. The size is a power
    of two, long enough for the lowest resonance to ring out. */
std::vector<float> minimumPhase (int size, double sampleRate, const GainDb&);

/** A straight line in decibels between points on a logarithmic scale of frequency. */
struct CurvePoint { double hz, db; };
double curveAt (std::span<const CurvePoint>, double hz);

/** A resonance as it adds to a gain in decibels: a bell that is `octaves` wide. */
double bell (double hz, double center, double db, double octaves);

/** Noise that is the same at every run, with a mean square of 1. */
std::vector<float> whiteNoise (std::size_t length, unsigned seed);

/** Octaves from 31.5 Hz up, whose gains blend into each other and keep the power flat. */
inline constexpr int numOctaves = 10;
inline constexpr double centerOf (int octave)           { return 31.5 * (double) (1 << octave); }
double octaveGain (int octave, double hz);

/** A value for each octave, read between them for any frequency. */
struct Octaves
{
    std::array<double, numOctaves> values {};
    double at (double hz) const;
};

/** Adds noise whose power in each octave follows a function of time: variance per sample, as if the
    noise were white. The noise of `other` is mixed in by `shared` (0 to 1) for each octave, which makes
    two responses alike there. */
struct NoiseField
{
    std::function<double (int octave, double seconds)> power;
    unsigned seed = 1, otherSeed = 1;
    Octaves shared {};
};

void addNoise (std::vector<float>& to, double sampleRate, const NoiseField&);

/** The mean square of what comes out for noise with as much energy in each octave as in the next, compared with what went in. */
double loudness (const std::vector<float>& response);

/** The next size of a transform that holds this many samples. */
int transformSize (std::size_t length);
}
