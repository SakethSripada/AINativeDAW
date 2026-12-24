#include "TuneDevice.h"

namespace daw::dsp
{
using namespace tune;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "sung", "Sung Pitch", Unit::semitones },
    { "note", "Note", Unit::semitones },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};
}

TuneDevice::TuneDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = table[i].defaultValue;
}

std::span<const MeterInfo> TuneDevice::meters() const           { return meterTable; }

float TuneDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case sungMeter:     return voice.sungNote();
        case noteMeter:     return voice.chosenNote();
        case inputMeter:    return frame.inputDb();
        case outputMeter:   return frame.outputDb();
        default:            return 0;
    }
}

void TuneDevice::prepare (const Setup& setup)
{
    voice.prepare (setup.sampleRate, (SungInput::Range) (int) values[range]);
    isLive = (int) values[engine] == liveEngine;
    latency = isLive ? LiveShifter::latency (voice.pitch()) : PsolaVoice::latency (voice.pitch());
    live.prepare (setup.sampleRate, latency);
    frame.prepare (setup.sampleRate, latency);
    readingsPerSecond = setup.sampleRate / voice.pitch().hop();
    trace.prepare (512);
    reset();
}

void TuneDevice::reset()
{
    applyParameters();
    frame.reset();
    voice.reset();
    natural.reset();
    live.reset();
    held.clear();
}

void TuneDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void TuneDevice::applyParameters()
{
    const auto key = keysetting::keyFor (song, values[follow] >= 0.5f, (int) values[root], (int) values[scale]);
    settings.notes = 0;

    for (int n = 0; n < 12; ++n)
        if (values[(std::size_t) (firstNote + n)] >= 0.5f && key.scale.contains (n, key.root))
            settings.notes = (std::uint16_t) (settings.notes | 1 << n);

    settings.reference = 12.0 * std::log2 (values[reference] / 440.0);
    settings.retuneSeconds = values[retune] * 0.001;
    settings.amount = values[amount] * 0.01;
    settings.humanise = values[humanise] * 0.01;
    settings.flexCents = values[flex];
    settings.vibratoCents = values[vibrato];
    settings.vibratoHz = values[vibratoRate];
    settings.vibratoDelay = values[vibratoDelay] * 0.001;
    settings.played = (PitchCorrector::Played) (int) values[played];
    motion = { .share = 1, .semitones = values[transpose], .formantSemitones = values[formant] };
    frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
}

void TuneDevice::process (Block& block)
{
    const bool isOtherKey = block.transport.keyRoot != song.keyRoot || block.transport.keyNotes != song.keyNotes;
    song = block.transport;
    if (isOtherKey) applyParameters();

    events = block.events;
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
    held.take (events, block.numSamples);
}

void TuneDevice::processChunk (EffectFrame::Chunk& chunk)
{
    for (int done = 0; done < chunk.numSamples;)
    {
        const int count = std::min (chunk.numSamples - done, voice.untilReading());
        voice.write (chunk.audio[0] + done, chunk.audio[1] + done, count);
        render (chunk, done, count);
        done += count;
        held.take (events, chunk.start + done);
        if (voice.update (settings, held)) showPitch();
    }
}

void TuneDevice::render (const EffectFrame::Chunk& chunk, int start, int numSamples)
{
    float* const left = chunk.audio[0] + start;
    float* const right = chunk.audio[1] + start;
    const double time = (double) (voice.sound().written() - numSamples - latency);

    if (isLive)
        return live.render (voice.sound(), voice.history(), motion.semitones, time, numSamples, left, right);

    EffectFrame::Ramp rest;
    std::fill_n (left, numSamples, 0.0f);
    std::fill_n (right, numSamples, 0.0f);
    natural.render (voice.sound(), voice.marks(), voice.history(), motion, time, numSamples, left, right, rest.data());

    for (int n = 0; n < numSamples; ++n)
    {
        left[n] += rest[n] * chunk.dry[0][start + n];
        right[n] += rest[n] * chunk.dry[1][start + n];
    }
}

void TuneDevice::showPitch()
{
    if (! trace.isActive()) return;
    const float pitch = voice.sungNote();
    const AudioTap::Frame now { pitch, pitch < 0 ? -1.0f : pitch + (float) (voice.history().newest().shift + motion.semitones) };
    trace.write (std::span (&now, 1));
}
}
