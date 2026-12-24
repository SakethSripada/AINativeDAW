#include "ResonanceDevice.h"
#include "dsp/devices/CommonParameters.h"
#include <utility>

namespace daw::dsp
{
const std::array<ParameterInfo, ResonanceParameters::count> ResonanceParameters::table
{{
    { "depth", "Depth", 0, 100, 50, Unit::percent, Scale::linear, {}, "How much of what sticks out is taken away." },
    { "tolerance", "Tolerance", 0, 12, 3, Unit::decibels, Scale::linear, {},
      "How far a note may stick out of the octave around it before it is turned down. Lower touches more of the sound." },
    { "maxCut", "Most", 1, 36, 18, Unit::decibels, Scale::linear, {}, "The most that any frequency is turned down." },
    common::choice ("detail", "Detail", details, 1, "How narrow the cuts are. Fine takes out single notes, Broad calms whole regions.", false),
    { "attack", "Attack", 1, 200, 5, Unit::milliseconds, Scale::logarithmic, {}, "How quickly something that sticks out is turned down, once it is noticed, which takes about 15 ms and longer for low notes." },
    { "release", "Release", 10, 1000, 60, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the sound comes back. Low notes take longer." },
    { "lowEdge", "From", lowOff, 5000, 120, Unit::hertz, Scale::logarithmic, {}, "Leaves alone what is below this frequency; off at 20 Hz." },
    { "highEdge", "To", 500, highOff, highOff, Unit::hertz, Scale::logarithmic, {}, "Leaves alone what is above this frequency; off at 20 kHz." },
    { "focusFreq", "Focus Frequency", 50, 16000, 3500, Unit::hertz, Scale::logarithmic, {}, "Where Focus makes it work harder or less." },
    { "focus", "Focus", -100, 100, 0, Unit::percent, Scale::linear, {}, "Works up to twice as hard around the focus frequency, or not at all there." },
    common::toggle ("removed", "Hear Removed", false, "Plays only what is taken away, to check that nothing good is lost."),
    common::mix,
    common::output,
    common::bypass
}};

namespace
{
constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};
}

float ResonanceParameters::weightAt (std::span<const float> v, double hz)
{
    // Each edge takes a third of an octave to go from nothing to all.
    const auto within = [] (double octaves) { return std::clamp (octaves * 3 + 0.5, 0.0, 1.0); };
    const double at = std::max (hz, 1.0);
    double weight = 1;
    if (v[lowEdge] > lowOff)   weight *= within (std::log2 (at / v[lowEdge]));
    if (v[highEdge] < highOff) weight *= within (std::log2 (v[highEdge] / at));

    const double distance = std::log2 (at / v[focusFrequency]) / 0.7;
    return (float) (weight * (1 + v[focus] * 0.01 * std::exp (-distance * distance)));
}

std::unique_ptr<Processor> ResonanceDevice::create()            { return std::make_unique<ResonanceDevice>(); }
std::span<const MeterInfo> ResonanceDevice::meters() const      { return meterTable; }

float ResonanceDevice::meterValue (std::size_t index) const
{
    return index == 0 ? most.load (std::memory_order_relaxed) : index == 1 ? frame.inputDb() : frame.outputDb();
}

ResonanceDevice::ResonanceDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

void ResonanceDevice::prepare (const Setup& setup)
{
    gain.prepare (setup.sampleRate, Parameters::bandwidths[(std::size_t) values[Parameters::detail]]);
    listen.prepare (setup.sampleRate, 0.02);
    frame.prepare (setup.sampleRate, 0);
    reset();
}

void ResonanceDevice::applySettings()
{
    using P = Parameters;
    haveSettingsChanged = false;
    sinceApplied = 0;

    // More than one for one, because the octave that a ring is compared with contains the ring too.
    gain.setSettings ({ values[P::depth] * 0.015f, values[P::tolerance], values[P::maxCut], values[P::attack] * 0.001, values[P::release] * 0.001 });
    if (std::exchange (haveWeightsChanged, false)) gain.setWeights ([this] (double hz) { return P::weightAt (values, hz); });
}

/** What is taken away is heard by itself, whatever the mix is. */
void ResonanceDevice::mixDown()
{
    using P = Parameters;
    frame.setParameters (values[P::removed] >= 0.5f ? 100.0f : values[P::mix], values[P::output], values[P::bypass] >= 0.5f);
}

void ResonanceDevice::reset()
{
    using P = Parameters;
    haveWeightsChanged = true;
    applySettings();
    listen.setTarget (values[P::removed]);
    listen.snap (listen.targetValue());
    mixDown();
    frame.reset();
    gain.reset();
    untilShown = 0;
    for (auto& s : shown) s = 0;
    most = 0;
}

void ResonanceDevice::setParameter (std::size_t index, float value)
{
    using P = Parameters;
    values[index] = value;

    switch ((P::Index) index)
    {
        case P::removed:                            listen.setTarget (value); mixDown(); break;
        case P::mix: case P::output: case P::bypass: mixDown(); break;
        case P::lowEdge: case P::highEdge: case P::focusFrequency: case P::focus:
            haveWeightsChanged = haveSettingsChanged = true;
            break;

        default:                                    haveSettingsChanged = true; break;
    }
}

void ResonanceDevice::process (Block& block)
{
    frame.process (block, [this] (const EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void ResonanceDevice::processChunk (const EffectFrame::Chunk& chunk)
{
    // Working out the weights takes a while, and the spectrum isn't looked at more often than this.
    if (haveSettingsChanged && sinceApplied >= applyEvery) applySettings();
    sinceApplied = std::min (applyEvery, sinceApplied + chunk.numSamples);

    gain.process (chunk.audio[0], chunk.audio[1], chunk.numSamples, chunk.sidechain[0], chunk.sidechain[1]);

    if (listen.isMoving() || listen.targetValue() > 0)
        for (int n = 0; n < chunk.numSamples; ++n)
        {
            const float amount = listen.next();
            for (std::size_t c = 0; c < 2; ++c)
                chunk.audio[c][n] += amount * (chunk.dry[c][n] - 2 * chunk.audio[c][n]);
        }

    if ((untilShown -= chunk.numSamples) > 0) return;
    untilShown += showEvery;
    float largest = 0;

    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        const double hz = SpectrumAnalyzer::frequencyOf ((int) i), half = std::exp2 (1.0 / 24);
        const float now = gain.mostReductionBetween (hz / half, hz * half);
        shown[i].store (now, std::memory_order_relaxed);
        largest = std::max (largest, now);
    }
    most.store (largest, std::memory_order_relaxed);
}
}
