#include "CharacterDevice.h"
#include "dsp/core/FastMath.h"

namespace daw::dsp
{
namespace
{
constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

/** The curve behind the gain cell: how far a full-scale sound is pushed into it, how much more for each dB
    of reduction, and how unevenly the two halves of the wave are treated. All at 100 % of color. */
struct Circuit { float drive, perDecibel, uneven; };

constexpr std::array<Circuit, CharacterParameters::numModels> circuits
{{
    { 0.9f, 0.03f, 0.45f },
    { 1.2f, 0.20f, 0.08f },
    { 1.1f, 0.09f, 0.80f },
    { 0.5f, 0.02f, 0.06f }
}};

constexpr double usualLevelDb = -10, usualPeak = 0.316;                    // that automatic makeup is for
}

std::unique_ptr<Processor> CharacterDevice::create()            { return std::make_unique<CharacterDevice>(); }
std::span<const MeterInfo> CharacterDevice::meters() const      { return meterTable; }

float CharacterDevice::meterValue (std::size_t index) const
{
    return index == 0 ? reduction.value() : index == 1 ? frame.inputDb() : frame.outputDb();
}

CharacterDevice::CharacterDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

GainCell::Settings CharacterDevice::cellSettings (std::span<const float> v)
{
    using P = Parameters;
    return { (P::Model) (int) v[P::model], v[P::threshold], v[P::ratio], v[P::attack] * 0.01, v[P::release] * 0.01, v[P::autoRelease] >= 0.5f };
}

void CharacterDevice::applySettings()
{
    using P = Parameters;
    const auto cell = cellSettings (values);
    for (auto& c : cells) c.set (cell);

    const auto& circuit = circuits[(std::size_t) cell.model];
    threshold.setTarget (values[P::threshold]);
    link.setTarget (values[P::link] * 0.01f);
    makeup.setTarget (dbToGain (values[P::makeup]));
    automatic.setTarget (values[P::autoMakeup]);
    usual.set (cell);
    color.setTarget (values[P::color] * 0.01f);
    driveBase.setTarget (circuit.drive);
    roughness.setTarget (circuit.perDecibel);
    uneven.setTarget (circuit.uneven);
    filter.setSettings ({ .highPassHz = values[P::sidechainLowCut] > P::lowCutOff ? values[P::sidechainLowCut] : SidechainFilter::highPassOff });
    frame.setParameters (values[P::mix], values[P::output], values[P::bypass] >= 0.5f);

    // Long enough to bridge the gap between two halves of a low wave. The fastest model hears more of each wave.
    peakFall = (float) std::exp (-1 / ((cell.model == P::transistor ? 0.012 : 0.025) * sampleRate));
}

void CharacterDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    for (auto& c : cells) c.prepare (sampleRate);
    usual.prepare (sampleRate);
    for (auto* s : { &threshold, &link, &makeup, &automatic, &color, &roughness, &driveBase, &uneven }) s->prepare (sampleRate, 0.03);
    makeup.prepare (sampleRate, 0.08);
    filter.prepare (sampleRate);
    oversampler.prepare ({ .factor = factor, .filter = Oversampler::Filter::linearPhase, .sampleRate = sampleRate, .maxBlockSize = EffectFrame::maxChunk });
    for (auto& b : blockers) b.prepare (sampleRate);
    reduction.prepare (sampleRate);
    frame.prepare (sampleRate, latencySamples());
    reset();
}

void CharacterDevice::reset()
{
    applySettings();
    for (auto& c : cells) c.reset();
    usual.settle (usualLevelDb - values[Parameters::threshold]);
    for (auto* s : { &threshold, &link, &makeup, &automatic, &color, &roughness, &driveBase, &uneven }) s->snap (s->targetValue());
    peaks = {};
    filter.reset();
    oversampler.reset();
    saturator.reset();
    (void) saturator.process (uneven.targetValue());         // as if silence had gone through it for ever
    lastClean = {};
    for (auto& b : blockers) b.reset();
    reduction.reset();
    frame.reset();
}

void CharacterDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applySettings();
}

void CharacterDevice::process (Block& block)
{
    frame.process (block, [this] (const EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void CharacterDevice::processChunk (const EffectFrame::Chunk& chunk)
{
    const int count = chunk.numSamples;
    Ramp heard[2], reductions[2], after;
    float* hearing[] { heard[0].data(), heard[1].data() };

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (chunk.sidechain[c] != nullptr ? chunk.sidechain[c] : chunk.audio[c], count, hearing[c]);

    filter.process (hearing, count);
    float most = 0;

    for (int n = 0; n < count; ++n)
    {
        for (std::size_t c = 0; c < 2; ++c) peaks[c] = std::max ({ std::abs (heard[c][n]), peaks[c] * peakFall, 1.0e-7f });
        const float together = link.next(), loudest = std::max (peaks[0], peaks[1]), from = threshold.next();

        // What a usual sound loses is always given back in front of the coloring, which then hears the same level
        // at any threshold, and taken away again behind it unless it is wanted. It lets go and turns down as the
        // sound does, so moving the threshold leaves no hole.
        const auto up = (float) usual.next (usualLevelDb - from);
        after[n] = makeup.next() * fastDbToGain (up * (automatic.next() - 1));

        for (std::size_t c = 0; c < 2; ++c)
        {
            const auto db = (float) cells[c].next (fastGainToDb (peaks[c] + together * (loudest - peaks[c])) - from);
            most = std::max (most, db);
            reductions[c][n] = db;
            chunk.audio[c][n] *= fastDbToGain (up - db);
        }

    }

    reduction.update (most, count);
    colorIn (chunk.audio.data(), reductions, count);

    for (auto* channel : chunk.audio)
        for (int n = 0; n < count; ++n) channel[n] *= after[n];
}

void CharacterDevice::colorIn (float* const* audio, const Ramp* reductionsDb, int numSamples)
{
    const auto high = oversampler.up (audio[0], audio[1], numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        const double amount = color.next();
        const double base = driveBase.next(), rough = roughness.next(), offset = uneven.next(), root = std::sqrt (1 + offset * offset);
        const Double2 drive = Double2 (std::min (30.0f, reductionsDb[0][n]), std::min (30.0f, reductionsDb[1][n])) * rough + base;

        // A usual sound keeps its level, however hard it is pushed.
        const auto curve = [] (Double2 x) { return x / sqrt (x * x + 1.0); };
        const Double2 level = Double2 (2 * usualPeak) / (curve (drive * usualPeak + offset) + curve (drive * usualPeak - offset));

        for (int i = n * factor; i < (n + 1) * factor; ++i)
        {
            // The saturator is half a sample late, so the clean sound has to be too.
            const Double2 x (high.left[i], high.right[i]), clean = (x + lastClean) * 0.5;
            lastClean = x;
            const auto y = clean + ((saturator.process (x * drive + offset) - offset / root) * level - clean) * amount;
            high.left[i] = (float) y.first();
            high.right[i] = (float) y.second();
        }
    }

    oversampler.down (audio[0], audio[1], numSamples);

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < numSamples; ++n)
            audio[c][n] = (float) blockers[c].process (audio[c][n]);
}
}
