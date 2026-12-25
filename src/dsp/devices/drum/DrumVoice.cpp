#include "DrumVoice.h"
#include "dsp/core/Sine.h"

namespace daw::dsp::drum
{
namespace
{
constexpr int stepLength = 16;

double decayFor (double seconds, double sampleRate)     { return std::exp (-6.9077553 / (seconds * sampleRate)); }

/** A square wave whose edges are rounded over one sample either side, which removes most of
    its aliasing. */
double squareOfTurns (double phase, double increment)
{
    const auto edge = [increment] (double t)
    {
        if (t < increment)          { t /= increment; return t + t - t * t - 1.0; }
        if (t > 1.0 - increment)    { t = (t - 1.0) / increment; return t * t + t + t + 1.0; }
        return 0.0;
    };

    return (phase < 0.5 ? 1.0 : -1.0) + edge (phase) - edge (phase < 0.5 ? phase + 0.5 : phase - 0.5);
}
}

void DrumVoice::start (const Recipe& recipe, const Hit& hit, double rate)
{
    id = hit.noteId;
    sampleRate = rate;
    gainLeft = recipe.gain * hit.gain * std::min (1.0, 1.0 - hit.pan);
    gainRight = recipe.gain * hit.gain * std::min (1.0, 1.0 + hit.pan);
    width = hit.width;
    random = Random (hit.seed);
    glide.jumpTo (hit.pitch);
    fade.reset();
    holdLeft = (int) (recipe.hold * rate);
    stepLeft = 0;

    // Pitching a drum moves its noise as well, but half as far, as a bigger drum has the same wires.
    const double noiseRatio = std::exp2 ((hit.pitch - 60.0) / 24.0), metalRatio = std::exp2 ((hit.pitch - 60.0) / 12.0);

    const auto makeBand = [&] (double low, double lowQ, double high, double highQ, double ratio)
    {
        Band band;
        band.lowCut = Svf::Coefficients::highPass (std::min (low * ratio, 0.4 * rate), lowQ, rate);
        band.highCut = Svf::Coefficients::lowPass (std::min (high * ratio, 0.45 * rate), highQ, rate);
        return band;
    };

    numPartials = numNoises = numSquares = 0;

    for (auto& p : recipe.partials)
        if (p.gain > 0.0)
            partials[(std::size_t) numPartials++] = { p.hz, recipe.phase, -1.0, 0, p.gain, decayFor (p.decay, rate), p.sweeps };

    for (auto& n : recipe.noises)
        if (n.gain > 0.0)
        {
            auto& noise = noises[(std::size_t) numNoises++];
            noise = {};
            noise.band = makeBand (n.lowCut, n.lowCutQ, n.highCut, n.highCutQ, noiseRatio);
            noise.gain = n.gain;
            noise.decay = decayFor (n.decay, rate);
            noise.shortDecay = decayFor (std::max (0.001, n.spacing * 1.6), rate);
            noise.strikesLeft = n.strikes;
            noise.spacing = (int) (n.spacing * rate);
            noise.rise = n.rise > 0.0 ? 1.0 - std::exp (-3.0 / (n.rise * rate)) : 1.0;
        }

    if (recipe.metal.gain > 0.0)
    {
        numSquares = recipe.metal.numSquares;
        metalBand = makeBand (recipe.metal.lowCut, 0.7071, recipe.metal.highCut, 0.7071, metalRatio);
        metalLowCut.reset();
        metalLowCutSide.reset();
        metalLevel = recipe.metal.gain;
        metalDecay = decayFor (recipe.metal.decay, rate);
        strikeLevel = recipe.metal.strike;
        strikeDecay = decayFor (0.012, rate);

        for (int i = 0; i < numSquares; ++i)
            squares[(std::size_t) i] = { recipe.metal.hz[(std::size_t) i], 0.5 + 0.5 * random.bipolar(), 0 };
    }
    else
    {
        metalLevel = strikeLevel = 0;
    }

    for (std::size_t i = 0; i < sweepLevels.size(); ++i)
    {
        sweepLevels[i] = recipe.sweeps[i].semitones;
        sweepDecays[i] = std::exp (-stepLength / (recipe.sweeps[i].seconds * rate));
    }

    for (auto& d : drives) d.reset();
    driveAmount = std::pow (10.0, recipe.driveDb * 0.05) - 1.0;
    loudest = 1;
    isMono = false;
    active = true;
}

void DrumVoice::beginStep (double bend)
{
    const double semitones = glide.value() - 60.0 + bend;
    const double settled = std::exp2 (semitones / 12.0) / sampleRate;
    const double swept = std::exp2 ((semitones + sweepLevels[0] + sweepLevels[1]) / 12.0) / sampleRate;
    loudest = metalLevel;
    isMono = isMono || width == 0.0 || (numSquares == 0 && std::all_of (noises.begin(), noises.begin() + numNoises, [] (auto& n) { return n.hasEnded(); }));

    for (int i = 0; i < numPartials; ++i)
    {
        auto& p = partials[(std::size_t) i];
        const double target = std::min (0.45, p.hz * (p.sweeps ? swept : settled));
        if (p.increment < 0.0) p.increment = target;
        p.step = (target - p.increment) / stepLength;
        loudest = std::max (loudest, p.level);
    }

    for (int i = 0; i < numSquares; ++i)
        squares[(std::size_t) i].increment = std::min (0.25, squares[(std::size_t) i].hz * settled);

    for (int i = 0; i < numNoises; ++i)
    {
        auto& n = noises[(std::size_t) i];
        loudest = std::max (loudest, n.strikesLeft > 0 ? n.gain : n.level);
    }

    glide.advance (stepLength);
    for (std::size_t i = 0; i < sweepLevels.size(); ++i)
    {
        sweepLevels[i] *= sweepDecays[i];
        if (sweepLevels[i] < 1.0e-6) sweepLevels[i] = 0;
    }

    if (loudest < silence) fade.start ((int) (endFadeSeconds * sampleRate));
    stepLeft = stepLength;
}

DrumVoice::Pair DrumVoice::Band::process (Pair x)
{
    return { high[0].process (low[0].process (x.middle, lowCut), highCut), high[1].process (low[1].process (x.side, lowCut), highCut) };
}

double DrumVoice::Noise::nextLevel()
{
    if (strikesLeft > 0 && --untilStrike < 0)
    {
        level = gain;
        untilStrike = spacing;
        --strikesLeft;
    }

    risen += rise * (level - risen);
    level *= strikesLeft > 0 ? shortDecay : decay;
    return risen;
}

double DrumVoice::nextSkin()
{
    double sum = 0;
    const bool holds = holdLeft > 0;

    for (int i = 0; i < numPartials; ++i)
    {
        auto& p = partials[(std::size_t) i];
        sum += p.level * sineOfTurns (p.phase);
        p.phase += p.increment;
        p.phase -= std::floor (p.phase);
        p.increment += p.step;
        if (! holds) p.level *= p.decay;
    }

    if (holds) --holdLeft;
    return sum;
}

DrumVoice::Pair DrumVoice::nextNoise()
{
    Pair sum;

    for (int i = 0; i < numNoises; ++i)
    {
        auto& n = noises[(std::size_t) i];
        if (n.hasEnded()) continue;
        const double level = n.nextLevel();
        const auto filtered = n.band.process ({ level * random.bipolar(), level * width * random.bipolar() });
        sum.middle += filtered.middle;
        sum.side += filtered.side;
    }

    return sum;
}

DrumVoice::Pair DrumVoice::nextMetal()
{
    // Alternate squares lean to opposite sides.
    Pair sum;
    double sign = 1;

    for (int i = 0; i < numSquares; ++i)
    {
        auto& s = squares[(std::size_t) i];
        const double value = squareOfTurns (s.phase, s.increment);
        sum.middle += value;
        sum.side += sign * value;
        sign = -sign;
        s.phase += s.increment;
        s.phase -= std::floor (s.phase);
    }

    const double level = metalLevel * (1.0 + strikeLevel) / std::sqrt ((double) numSquares);
    metalLevel *= metalDecay;
    strikeLevel *= strikeDecay;

    auto filtered = metalBand.process ({ sum.middle * level, sum.side * level * width });
    return { metalLowCut.process (filtered.middle, metalBand.lowCut), metalLowCutSide.process (filtered.side, metalBand.lowCut) };
}

void DrumVoice::render (float* left, float* right, int numSamples, double bend)
{
    for (int i = 0; i < numSamples; ++i)
    {
        if (stepLeft == 0) beginStep (bend);
        --stepLeft;

        Pair sum { nextSkin(), 0 };

        for (const auto& part : { numNoises > 0 ? nextNoise() : Pair(), numSquares > 0 ? nextMetal() : Pair() })
        {
            sum.middle += part.middle;
            sum.side += part.side;
        }

        const double ending = fade.next();
        const double one = drives[0].process (sum.middle + sum.side, driveAmount, Drive::Curve::soft);
        const double other = isMono ? one : drives[1].process (sum.middle - sum.side, driveAmount, Drive::Curve::soft);
        left[i] += (float) (ending * gainLeft * one);
        right[i] += (float) (ending * gainRight * other);

        if (fade.isFinished())
        {
            kill();
            return;
        }
    }
}
}
