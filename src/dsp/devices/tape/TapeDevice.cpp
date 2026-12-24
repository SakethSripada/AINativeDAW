#include "TapeDevice.h"
#include <limits>

namespace daw::dsp
{
using namespace tape;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};
}

std::unique_ptr<Processor> TapeDevice::create()             { return std::make_unique<TapeDevice>(); }
std::span<const MeterInfo> TapeDevice::meters() const       { return meterTable; }
float TapeDevice::meterValue (std::size_t index) const      { return index == 0 ? frame.inputDb() : frame.outputDb(); }

TapeDevice::TapeDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = table[i].defaultValue;
}

void TapeDevice::prepare (const Setup& setup)
{
    magnetics.prepare (setup.sampleRate);
    transport.prepare (setup.sampleRate);
    noise.prepare (setup.sampleRate);
    cuts.prepare (setup.sampleRate);
    frame.prepare (setup.sampleRate, latencySamples());
    motion.prepare (1024);
    for (std::size_t i = 0; i < values.size(); ++i) setParameter (i, values[i]);
    reset();
}

void TapeDevice::reset()
{
    magnetics.reset (values);
    transport.reset (values);
    noise.reset (values);
    cuts.reset();
    frame.reset();
    untilMotion = 0;
}

void TapeDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case lowCut:                        cuts.setLowCut (value, value > lowCutOff); break;
        case highCut:                       cuts.setHighCut (value, value < highCutOff); break;
        case mix: case output: case bypass: frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f); break;

        default:
            magnetics.set (values);
            transport.set (values);
            noise.set (values);
            break;
    }
}

void TapeDevice::process (Block& block)
{
    frame.process (block, [this] (const EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void TapeDevice::processChunk (const EffectFrame::Chunk& chunk)
{
    float *left = chunk.audio[0], *right = chunk.audio[1];
    magnetics.process (left, right, chunk.numSamples);
    transport.process (left, right, chunk.numSamples);
    noise.add (chunk.dry.data(), left, right, chunk.numSamples);

    for (int n = 0; n < chunk.numSamples; ++n)
        cuts.process (left[n], right[n]);

    if ((untilMotion -= chunk.numSamples) <= 0)
    {
        untilMotion += motionStep;
        const AudioTap::Frame now { transport.cents(), transport.contact() };
        if (motion.isActive()) motion.write (std::span (&now, 1));
    }
}

double TapeDevice::tailSeconds() const
{
    const bool isNoisy = std::max ({ values[hiss], values[crackle], values[rumble] }) > 0;
    if (isNoisy && values[noiseFades] < 0.5f) return std::numeric_limits<double>::infinity();
    return isNoisy ? 0.5 + 1.5 * WearNoise::fadeSeconds : 0.05;
}
}
