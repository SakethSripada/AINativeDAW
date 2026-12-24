#include "VocoderDevice.h"

namespace daw::dsp
{
using namespace vocoder;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

/** The root of what the synth plays by itself lies within an octave from here, an E. */
constexpr int lowestIdleRoot = 40;
}

VocoderDevice::VocoderDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = table[i].defaultValue;
}

std::span<const MeterInfo> VocoderDevice::meters() const        { return meterTable; }
float VocoderDevice::meterValue (std::size_t index) const       { return index == inputMeter ? frame.inputDb() : frame.outputDb(); }

void VocoderDevice::prepare (const Setup& setup)
{
    isMouth = (int) values[engine] == mouthEngine;
    synth.prepare (setup.sampleRate);
    bands.prepare (setup.sampleRate);
    mouth.prepare (setup.sampleRate);
    latency = isMouth ? mouth.latency() : 0;
    frame.prepare (setup.sampleRate, latency);
    consonants.prepare (setup.sampleRate);
    hiss.prepare (setup.sampleRate, 0.02);
    fromSidechain.prepare (setup.sampleRate, 0.02);
    opening.prepare (setup.sampleRate, 0.02);
    reset();
}

void VocoderDevice::reset()
{
    applyParameters();
    bandSettings.bands = (int) std::lround (values[vocoder::bands]);
    frame.reset();
    synth.reset();
    bands.reset (bandSettings);
    mouth.reset();
    consonants.reset();
    hiss.snap (hiss.targetValue());
    fromSidechain.snap (0.0f);
    opening.snap (1.0f);
    within = 0;
}

void VocoderDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void VocoderDevice::applyParameters()
{
    synthSettings.wave = (Wave) (int) values[wave];
    synthSettings.octave = values[octave];
    synthSettings.detuneCents = values[detune];
    synthSettings.glideSeconds = values[glide] * 0.001;
    synthSettings.noise = values[noise] * 0.01f;
    updateIdleNotes();

    // The number of bands follows on its own, see processPiece().
    bandSettings.lowHz = values[low];
    bandSettings.highHz = values[high];
    bandSettings.shiftSemitones = values[shift];
    bandSettings.attackSeconds = values[attack] * 0.001;
    bandSettings.releaseSeconds = values[release] * 0.001;
    bandSettings.whiten = values[whiten] * 0.01f;
    bandSettings.isFrozen = values[freeze] >= 0.5f;
    mouthSettings = { bandSettings.attackSeconds, bandSettings.releaseSeconds, bandSettings.shiftSemitones, bandSettings.isFrozen };

    hiss.setTarget (bandSettings.isFrozen ? 0.0f : values[vocoder::consonants] * 0.01f);
    frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
}

void VocoderDevice::updateIdleNotes()
{
    const int note = lowestIdleRoot + (song.keyRoot - lowestIdleRoot % 12 + 12) % 12;
    const bool isMinor = (song.keyNotes >> 3 & 1) != 0 && (song.keyNotes >> 4 & 1) == 0;
    const auto pitch = (float) note;
    synthSettings.idlePitches = { pitch, pitch + 7.0f, pitch + (isMinor ? 15.0f : 16.0f) };
    synthSettings.numIdle = (int) values[idle];
}

void VocoderDevice::process (Block& block)
{
    const bool isOtherKey = block.transport.keyRoot != song.keyRoot || block.transport.keyNotes != song.keyNotes;
    song = block.transport;
    if (isOtherKey) updateIdleNotes();

    events = block.events;
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
    takeEvents (std::numeric_limits<int>::max());
}

/** Notes start at the next tick, whatever the size of the block. */
void VocoderDevice::takeEvents (int before)
{
    for (; ! events.empty() && events.front().sampleOffset < before; events = events.subspan (1))
        synth.handle (events.front(), synthSettings);
}

void VocoderDevice::processChunk (EffectFrame::Chunk& chunk)
{
    for (int done = 0; done < chunk.numSamples;)
    {
        const int count = std::min (chunk.numSamples - done, tick - within);
        if (within == 0) takeEvents (chunk.start + done + 1);
        processPiece (chunk, done, count);
        done += count;
        within = (within + count) % tick;
    }
}

void VocoderDevice::processPiece (EffectFrame::Chunk& chunk, int start, int numSamples)
{
    std::array<float, tick> voice, left, right;
    synth.render (synthSettings, left.data(), right.data(), within, numSamples);

    // Without anything routed, the synth steps in.
    const bool isRouted = chunk.sidechain[0] != nullptr;
    fromSidechain.setTarget (isRouted && (int) values[source] == sidechain ? 1.0f : 0.0f);

    for (int n = 0; n < numSamples; ++n)
    {
        const auto i = (std::size_t) n;
        const float other = fromSidechain.next();
        left[i] += other * ((isRouted ? chunk.sidechain[0][start + n] : 0.0f) - left[i]);
        right[i] += other * ((isRouted ? chunk.sidechain[1][start + n] : 0.0f) - right[i]);
        voice[i] = 0.5f * (chunk.audio[0][start + n] + chunk.audio[1][start + n]);
    }

    if (isMouth)
    {
        mouth.process (voice.data(), left.data(), right.data(), mouthSettings, numSamples);
    }
    else
    {
        // All filters change with the number of bands, which has to happen in silence.
        const int wanted = (int) std::lround (values[vocoder::bands]);

        if (within == 0 && wanted != bandSettings.bands)
        {
            opening.setTarget (0.0f);

            if (! opening.isMoving())
            {
                bandSettings.bands = wanted;
                bands.reset (bandSettings);
                opening.setTarget (1.0f);
            }
        }

        bands.process (voice.data(), left.data(), right.data(), bandSettings, within, numSamples);
    }

    for (int n = 0; n < numSamples; ++n)
    {
        const auto i = (std::size_t) n;
        const float open = opening.next(), hissing = hiss.next();
        double l = chunk.dry[0][start + n], r = chunk.dry[1][start + n];
        consonants.process (l, r);
        chunk.audio[0][start + n] = open * left[i] + hissing * (float) l;
        chunk.audio[1][start + n] = open * right[i] + hissing * (float) r;
    }
}
}
