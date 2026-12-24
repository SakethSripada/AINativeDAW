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

constexpr double usualLevelDb = -10;                    // that automatic makeup is for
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
    makeup.setTarget (values[P::makeup] + (values[P::autoMakeup] >= 0.5f ? (float) GainCell::reductionFor (usualLevelDb, cell) : 0.0f));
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
    for (auto* s : { &threshold, &link, &makeup, &color, &roughness, &driveBase, &uneven }) s->prepare (sampleRate, 0.03);
    filter.prepare (sampleRate);
    oversampler.prepare ({ .factor = factor, .sampleRate = sampleRate, .maxBlockSize = EffectFrame::maxChunk });
    for (auto& b : blockers) b.prepare (sampleRate);
    reduction.prepare (sampleRate);
    frame.prepare (sampleRate, latencySamples());
    reset();
}

void CharacterDevice::reset()
{
    applySettings();
    for (auto& c : cells) c.reset();
    for (auto* s : { &threshold, &link, &makeup, &color, &roughness, &driveBase, &uneven }) s->snap (s->targetValue());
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
    Ramp heard[2], reductions[2], mean;
    float* hearing[] { heard[0].data(), heard[1].data() };

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (chunk.sidechain[c] != nullptr ? chunk.sidechain[c] : chunk.audio[c], count, hearing[c]);

    filter.process (hearing, count);
    float most = 0;

    for (int n = 0; n < count; ++n)
    {
        for (std::size_t c = 0; c < 2; ++c) peaks[c] = std::max ({ std::abs (heard[c][n]), peaks[c] * peakFall, 1.0e-7f });
        const float together = link.next(), loudest = std::max (peaks[0], peaks[1]), up = makeup.next(), from = threshold.next();

        for (std::size_t c = 0; c < 2; ++c)
        {
            const auto db = (float) cells[c].next (fastGainToDb (peaks[c] + together * (loudest - peaks[c])) - from);
            most = std::max (most, db);
            reductions[c][n] = db;
            chunk.audio[c][n] *= fastDbToGain (up - db);
        }

        mean[n] = 0.5f * (reductions[0][n] + reductions[1][n]);
    }

    reduction.update (most, count);
    colorIn (chunk.audio.data(), mean, count);
}

void CharacterDevice::colorIn (float* const* audio, const Ramp& reductionDb, int numSamples)
{
    const auto high = oversampler.up (audio[0], audio[1], numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        const double amount = color.next();
        const double drive = driveBase.next() + roughness.next() * std::min (30.0f, reductionDb[n]), offset = uneven.next();
        const double root = std::sqrt (1 + offset * offset), level = root * root * root / drive;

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
