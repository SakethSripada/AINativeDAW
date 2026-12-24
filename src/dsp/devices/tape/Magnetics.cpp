#include "Magnetics.h"
#include "dsp/core/FastMath.h"
#include "dsp/filter/MatchedDesign.h"

namespace daw::dsp::tape
{
namespace
{
constexpr int factor = 4;
constexpr double bumpQ = 0.9;
constexpr std::array<double, 3> stickiness { 0.04, 0.22, 1 };      // of the particles, from the ones that turn most easily
constexpr double reference = 0.25;                      // the peak of a tone that keeps its level at any drive

/** Of the speeds, from fast to slow, and at the end those of a record. */
constexpr std::array<double, 6> emphasisDbs { 2, 4, 6, 8, 10, 5 }, lossHzs { 26000, 21000, 16000, 11500, 8500, 15000 }, bumpHzs { 105, 62, 42, 34, 52, 38 };
}

Magnetics::Goal Magnetics::goalFor (const Values& v)
{
    const auto kind = (Medium) (int) v[medium];
    const auto row = kind == Medium::record ? 5u : (std::size_t) v[speed];
    const double under = std::max (0.0f, -v[bias]) * 0.01, over = std::max (0.0f, v[bias]) * 0.01, isCassette = kind == Medium::cassette ? 1 : 0;

    return { emphasisDbs[row] + 3 * isCassette, 2600, lossHzs[row] * (1 - 0.18 * isCassette) * std::exp2 (-0.8 * over), bumpHzs[row], v[Parameter::bump] * 0.05,
             4 * under - 4 * over, kind == Medium::record ? 0.22 : isCassette * 0.05, 0.14 * under * under + 0.02 * under };
}

double Magnetics::responseDb (const Values& v, double hz)
{
    const auto g = goalFor (v);
    const double lossRatio = hz / g.lossHz, bumpRatio = hz / g.bumpHz, amount = std::pow (10.0, g.bumpDb / 20) - 1;
    const double band = 1 / (1 + std::pow (bumpQ * (bumpRatio - 1 / bumpRatio), 2)), shelf = 1 / (1 + std::pow (5000 / hz, 2));
    return -10 * std::log10 (1 + std::pow (lossRatio, 4)) + 10 * std::log10 (1 + (amount * amount + 2 * amount) * band) + g.sheenDb * shelf;
}

void Magnetics::prepare (double rate)
{
    sampleRate = rate;
    glide = onePoleCoefficient (0.03, sampleRate / tick);
    gain.prepare (sampleRate, 0.03);
    makeup.prepare (sampleRate, 0.03);
    // The saturator is half a sample late, and the filters around it 7 microseconds.
    const int innerDelay = (int) std::lround (0.5 + factor * 0.75e-5 * sampleRate);
    oversampler.prepare ({ .factor = factor, .filter = Oversampler::Filter::linearPhase, .sampleRate = sampleRate, .maxBlockSize = maxChunk, .innerDelay = innerDelay });
    for (auto& b : blockers) b.prepare (sampleRate);
}

void Magnetics::set (const Values& v)
{
    const auto g = goalFor (v);
    wanted = { g.emphasisDb, std::log2 (g.emphasisHz), std::log2 (g.lossHz), std::log2 (g.bumpHz), g.bumpDb, g.sheenDb, g.uneven, g.stick };
    isMoving = true;

    const double driven = dbToGain (v[drive]);
    gain.setTarget ((float) driven);
    makeup.setTarget ((float) (std::sqrt (1 + driven * driven * reference * reference) / (driven * std::sqrt (1 + reference * reference))));
}

void Magnetics::reset (const Values& v)
{
    set (v);
    now = wanted;
    isMoving = false;
    untilTick = 0;
    gain.snap (gain.targetValue());
    makeup.snap (makeup.targetValue());
    oversampler.reset();
    plays = {};
    saturator.reset();
    (void) saturator.process (now[6]);                       // as if silence had gone through it for ever
    for (auto* shelves : { &before, &after, &sheen }) for (auto& s : *shelves) s.reset();
    for (auto& l : loss) l.reset();
    bump.reset();
    for (auto& b : blockers) b.reset();
    updateFilters();
}

void Magnetics::updateFilters()
{
    const auto edge = [&] (double hz) { return fastTanPi (std::min (0.45, hz / sampleRate)); };
    emphasis = Shelf::Settings::make (1, std::pow (10.0, now[0] / 20), edge (std::exp2 (now[1])));
    deemphasis = emphasis.invert();
    sheenShape = Shelf::Settings::make (1, std::pow (10.0, now[5] / 20), edge (5000));
    const auto matched = designMatched (AnalogSection::lowPass (std::sqrt (0.5)), std::min (3.0, twoPi * std::exp2 (now[2]) / sampleRate));
    lossShapes = { matched.main.coefficients(), matched.correction.coefficients() };
    bumpShape = StereoSection::Coefficients::fromSvf (edge (std::exp2 (now[3])), 1 / bumpQ, 1, 1 / bumpQ * std::pow (10.0, now[4] / 20), 1);
}

void Magnetics::process (float* left, float* right, int numSamples)
{
    for (int start = 0; start < numSamples;)
    {
        if (untilTick == 0)
        {
            untilTick = tick;
            if (isMoving)
            {
                double farthest = 0;
                for (std::size_t i = 0; i < now.size(); ++i)
                {
                    now[i] += (wanted[i] - now[i]) * glide;
                    farthest = std::max (farthest, std::abs (wanted[i] - now[i]));
                }
                if (farthest < 1.0e-5) { now = wanted; isMoving = false; }
                updateFilters();
            }
        }

        const int count = isMoving ? std::min (untilTick, numSamples - start) : numSamples - start;
        float* chunk[] { left + start, right + start };

        for (std::size_t c = 0; c < 2; ++c)
            for (int n = 0; n < count; ++n) chunk[c][n] = (float) before[c].process (chunk[c][n], emphasis);

        gain.fill (gains.data(), count);
        makeup.fill (makeups.data(), count);
        const auto high = oversampler.up (chunk[0], chunk[1], count);
        const Double2 uneven = now[6], rest = now[6] / std::sqrt (1 + now[6] * now[6]), slope = std::pow (1 + now[6] * now[6], 1.5);
        const double creep = 1 / (0.1 * sampleRate * factor);
        std::array<Double2, numPlays> widths;
        for (std::size_t p = 0; p < widths.size(); ++p) widths[p] = now[7] * stickiness[p];

        for (int n = 0; n < high.numSamples; ++n)
        {
            const auto i = (std::size_t) (n / factor);
            const Double2 field = Double2 (high.left[n], high.right[n]) * (double) gains[i];
            Double2 sum = field;
            for (std::size_t p = 0; p < plays.size(); ++p) 
            {
                plays[p] = max (field - widths[p], min (field + widths[p], plays[p]));
                plays[p] += (field - plays[p]) * creep;        // nothing sticks for ever
                sum += plays[p];
            }
            const Double2 y = (saturator.process (sum * (1.0 / (numPlays + 1)) + uneven) - rest) * slope * (double) makeups[i];
            high.left[n] = (float) y.first();
            high.right[n] = (float) y.second();
        }

        oversampler.down (chunk[0], chunk[1], count);

        for (int n = 0; n < count; ++n)
        {
            for (std::size_t c = 0; c < 2; ++c)
                chunk[c][n] = (float) blockers[c].process (sheen[c].process (after[c].process (chunk[c][n], deemphasis), sheenShape));
            const auto y = bump.process (loss[1].process (loss[0].process ({ chunk[0][n], chunk[1][n] }, lossShapes[0]), lossShapes[1]), bumpShape);
            chunk[0][n] = (float) y.first();
            chunk[1][n] = (float) y.second();
        }

        start += count;
        untilTick = (untilTick - count) & (tick - 1);           // a power of two, so this counts down and starts again
    }
}
}
