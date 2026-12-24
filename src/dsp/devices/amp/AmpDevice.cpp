#include "AmpDevice.h"

namespace daw::dsp
{
using namespace amp;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

constexpr DataInfo texts[]
{
    { "file", "Cabinet file", DataInfo::Kind::file, "An audio file with the response of a cabinet, mono or stereo, as its path. Empty plays the built-in cabinet.", {} }
};

struct OwnCabinet final : PreparedData { ImpulsePtr impulse; };

constexpr int lookEvery = 4096;
constexpr double longestCabinet = 0.6;                  // seconds

/** A single click, which leaves the sound as it is. */
ImpulsePtr nothing (double sampleRate)
{
    auto impulse = std::make_shared<Impulse>();
    impulse->sampleRate = sampleRate;
    impulse->paths[0] = impulse->paths[1] = { 1.0f };
    return impulse;
}
}

AmpDevice::AmpDevice (ImpulseAudio::Reader reader)
    : readFile (reader), builder (convolver, [shaper = std::make_shared<ImpulseShaper>()] (const KernelBuilder::Wish& w, const ImpulsePtr& own, double rate)
      {
          const CabinetBody body { (int) w[0], w[1], w[2], w[3] };
          return shaper->shape (own != nullptr ? own : body.cabinet == 0 ? nothing (rate) : makeCabinet (body, w[4]), {}, rate, longestCabinet);
      })
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = table[i].defaultValue;
}

std::unique_ptr<Processor> AmpDevice::create()          { return std::make_unique<AmpDevice>(); }
std::span<const DataInfo> AmpDevice::data() const       { return texts; }
std::span<const MeterInfo> AmpDevice::meters() const    { return meterTable; }
float AmpDevice::meterValue (std::size_t index) const   { return index == 0 ? frame.inputDb() : frame.outputDb(); }

DataResult AmpDevice::prepareData (std::size_t, std::string_view text) const
{
    auto result = std::make_shared<OwnCabinet>();
    if (text.empty()) return { result };
    if (readFile == nullptr) return { nullptr, "files can't be read here" };

    std::string error;
    const auto audio = readFile (std::string (text), error);
    if (error.empty()) result->impulse = impulseFromAudio (audio, error);
    if (result->impulse == nullptr) return { nullptr, std::move (error) };
    return { result };
}

void AmpDevice::setData (std::size_t, std::shared_ptr<const PreparedData> data)
{
    builder.setOwn (static_cast<const OwnCabinet&> (*data).impulse);
}

void AmpDevice::wantCabinet()
{
    builder.want ({ values[cabinet], values[position] * 0.01f, values[distance] * 0.01f, values[amp::room] * 0.01f, values[spread] * 0.01f });
}

void AmpDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    isOffline = setup.isOffline;
    core.prepare (sampleRate);
    convolver.prepare ((int) (longestCabinet * sampleRate));
    wantCabinet();
    builder.prepare (sampleRate, isOffline);
    for (auto& b : blockers) b.prepare (sampleRate);
    heardFall = (float) std::exp (-1 / (0.02 * sampleRate));
    holding = (int) (0.05 * sampleRate);
    opening = (float) onePoleCoefficient (0.001, sampleRate);
    closing = (float) onePoleCoefficient (0.05, sampleRate);
    gateShare.prepare (sampleRate, 0.03);
    frame.prepare (sampleRate, latencySamples());
    reset();
}

void AmpDevice::reset()
{
    if (isOffline) builder.buildNow();
    convolver.reset();
    untilLook = 0;
    core.reset (values);
    for (auto& b : blockers) b.reset();
    heard = 0;
    held = holding;
    open = 1;
    isGateOpen = true;
    gateShare.setTarget (values[gate] > 0 ? 1.0f : 0.0f);
    gateShare.snap (gateShare.targetValue());
    frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
    frame.reset();
}

void AmpDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case cabinet: case position: case distance: case amp::room: case spread:    wantCabinet(); break;
        case gate:                              gateShare.setTarget (value > 0 ? 1.0f : 0.0f); break;
        case mix: case output: case bypass:     frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f); break;
        default:                                core.set (values); break;
    }
}

void AmpDevice::process (Block& block)
{
    frame.process (block, [this] (const EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

/** Listens to what comes in, where the notes still differ from the noise, and closes behind the amplifier. */
void AmpDevice::closeGate (const EffectFrame::Chunk& chunk)
{
    const float threshold = dbToGain (-85 + 0.55f * values[gate]);

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        heard = std::max ({ std::abs (chunk.dry[0][n]), std::abs (chunk.dry[1][n]), heard * heardFall });
        if (heard > threshold * 2.0f)       isGateOpen = true;
        if (heard > threshold)              held = holding;
        else if (held > 0 && --held == 0)   isGateOpen = false;

        const float wanted = isGateOpen ? 1.0f : 0.0f;
        open += (wanted - open) * (isGateOpen ? opening : closing);
        const float gain = 1 - gateShare.next() * (1 - open);
        for (auto* channel : chunk.audio) channel[n] *= gain;
    }
}

void AmpDevice::processChunk (const EffectFrame::Chunk& chunk)
{
    float *left = chunk.audio[0], *right = chunk.audio[1];
    core.process (left, right, chunk.numSamples);
    closeGate (chunk);

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < chunk.numSamples; ++n)
            chunk.audio[c][n] = (float) blockers[c].process (chunk.audio[c][n]);

    // An export has the time to wait for each cabinet, so it always sounds the same.
    for (int done = 0; done < chunk.numSamples;)
    {
        if (isOffline && untilLook == 0)
        {
            builder.buildNow();
            untilLook = lookEvery;
        }

        const int count = isOffline ? std::min (untilLook, chunk.numSamples - done) : chunk.numSamples;
        convolver.process (left + done, right + done, count);
        untilLook -= isOffline ? count : 0;
        done += count;
    }
}
}
