#pragma once

#include "dsp/impulse/Impulse.h"

namespace daw::dsp
{
/** What can be done to a response before audio goes through it. */
struct ImpulseShape
{
    double size = 1;                                    // stretches it, which also lowers its pitch
    double decay = 1, lowDecay = 1, highDecay = 1;      // times its own; the lows and highs on top of that
    double attackSeconds = 0;
    double length = 1;                                  // the share that is kept
    bool isReversed = false, isTrueStereo = true;

    bool operator== (const ImpulseShape&) const = default;
};

/** For drawing: the highest level in each of many equal stretches of time, for each ear, in dB below
    the highest of all. */
struct ImpulseOutline
{
    static constexpr std::size_t numColumns = 400;

    double seconds = 0, wholeSeconds = 0;               // whole is without anything cut off its end
    std::array<std::array<float, numColumns>, 2> levels {};
};

struct ShapedImpulse
{
    std::shared_ptr<const ConvolutionKernel> kernel;
    std::shared_ptr<const ImpulseOutline> outline;
};

/** Stretches, bends and turns round a response, and gives it a loudness that doesn't depend on any of
    that: a sound with as much energy in every octave comes out as loud as it went in. Not for the audio
    thread, and for one thread at a time. */
class ImpulseShaper
{
public:
    static constexpr double longestSeconds = 10;

    ShapedImpulse shape (const ImpulsePtr&, const ImpulseShape&, double sampleRate, double mostSeconds = longestSeconds);

private:
    static constexpr std::size_t numBands = 3;
    using Paths = std::array<std::vector<float>, ConvolutionKernel::numPaths>;

    void load (const ImpulsePtr&, double size, double sampleRate, double mostSeconds);
    void split();

    // Kept from one time to the next, as most changes need neither again.
    ImpulsePtr source;
    double loadedSize = 0, rate = 0;
    Paths loaded;
    std::array<Paths, numBands> bands;                  // empty until they are needed
    std::array<std::vector<double>, numBands> energies;     // of each band, over time

    std::size_t stepSize() const                        { return (std::size_t) (0.01 * rate); }
};
}
