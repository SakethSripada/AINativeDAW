#include "HarmonyDevice.h"

namespace daw::dsp
{
using namespace harmony;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "sung", "Sung Pitch", Unit::semitones },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels },
    { "voice1Pitch", "Voice 1", Unit::semitones },
    { "voice2Pitch", "Voice 2", Unit::semitones },
    { "voice3Pitch", "Voice 3", Unit::semitones },
    { "voice4Pitch", "Voice 4", Unit::semitones }
};

/** What an interpolated read needs around it. The lead waits for this too. */
constexpr int lineReach = 10;

constexpr float silentDb = -59.9f;
constexpr double mostLateness = 0.02, mostWander = 0.15;    // seconds and semitones, with everything loosened

float gainOf (float db)     { return db <= silentDb ? 0.0f : dbToGain (db); }
}

HarmonyDevice::HarmonyDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = table[i].defaultValue;
}

std::span<const MeterInfo> HarmonyDevice::meters() const        { return meterTable; }

float HarmonyDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case sungMeter:     return input.sungNote();
        case inputMeter:    return frame.inputDb();
        case outputMeter:   return frame.outputDb();
        default:            return index < std::size (meterTable) ? voices[index - firstVoiceMeter].shown.load (std::memory_order_relaxed) : 0.0f;
    }
}

void HarmonyDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    input.prepare (sampleRate, (SungInput::Range) (int) values[range]);
    latency = PsolaVoice::latency (input.pitch()) + lineReach;
    frame.prepare (sampleRate, latency);

    for (auto& v : voices)
    {
        v.line.prepare ((int) (0.08 * sampleRate) + lineReach);
        v.delay.prepare (sampleRate / input.pitch().hop(), 0.05);
        v.left.prepare (sampleRate, 0.03);
        v.right.prepare (sampleRate, 0.03);
        v.entry.prepare (sampleRate, 0.01);
    }

    leadGain.prepare (sampleRate, 0.02);
    speechGain.prepare (sampleRate, 0.02);
    reset();
}

void HarmonyDevice::reset()
{
    held = {};
    applyParameters();
    frame.reset();
    input.reset();
    std::uint32_t seed = 11;

    for (auto& v : voices)
    {
        v.singer.reset();
        v.line.reset();
        v.lateness.reset (seed++);
        v.wander.reset (seed++);
        v.left.snap (v.left.targetValue());
        v.right.snap (v.right.targetValue());
        v.shown = -1;
    }

    leadGain.snap (leadGain.targetValue());
    speechGain.snap (speechGain.targetValue());
    updateVoices (true);
}

void HarmonyDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void HarmonyDevice::applyParameters()
{
    key = keysetting::keyFor (song, values[follow] >= 0.5f, (int) values[root], (int) values[scale]);
    settings.notes = 0;

    for (int n = 0; n < 12; ++n)
        if ((int) values[mode] != steps || key.scale.contains (n, key.root))
            settings.notes = (std::uint16_t) (settings.notes | 1 << n);

    settings.retuneSeconds = values[retune] * 0.001;
    settings.amount = values[amount] * 0.01;
    settings.played = PitchCorrector::Played::ignored;
    leadGain.setTarget (gainOf (values[lead]));
    speechGain.setTarget (values[consonants] * 0.01f);
    frame.setParameters (100.0f, values[output], values[bypass] >= 0.5f);
    shareNotes();

    for (std::size_t i = 0; i < numVoices; ++i)
    {
        auto& v = voices[i];
        const bool sings = setting (i, on) >= 0.5f && (! isPlaying() || v.heldNote != 0);
        const float gain = sings ? gainOf (setting (i, level)) : 0.0f;
        const double turn = (setting (i, pan) + 100.0) * pi / 400.0;
        v.left.setTarget (gain * (float) std::cos (turn));
        v.right.setTarget (gain * (float) std::sin (turn));
    }
}

void HarmonyDevice::takeEvents (int before)
{
    if (events.empty() || events.front().sampleOffset >= before) return;
    held.take (events, before);
    applyParameters();
}

/** The keys that were pressed last go to the voices that are on, one each. A key keeps its voice for as long as it
    is among them, and an earlier one sounds again when there is room for it. */
void HarmonyDevice::shareNotes()
{
    std::array<std::int32_t, numVoices> wanted {};
    std::size_t numOn = 0, numWanted = 0, tooMany = 0;
    for (std::size_t i = 0; i < numVoices; ++i) numOn += setting (i, on) >= 0.5f;
    if (held.size() > numOn) tooMany = held.size() - numOn;

    held.forEach ([&] (const NoteEvent& e)
    {
        if (tooMany > 0) --tooMany;
        else             wanted[numWanted++] = e.noteId;
    });

    for (std::size_t i = 0; i < numVoices; ++i)
    {
        const auto kept = std::find (wanted.begin(), wanted.end(), voices[i].heldNote);
        if (voices[i].heldNote == 0 || kept == wanted.end() || setting (i, on) < 0.5f) voices[i].heldNote = 0;
        else                                                                           *kept = 0;
    }

    for (const auto id : wanted)
        if (id != 0)
            for (std::size_t i = 0; i < numVoices; ++i)
                if (voices[i].heldNote == 0 && setting (i, on) >= 0.5f)
                {
                    voices[i].heldNote = id;
                    break;
                }

    // A voice that has lost its key fades away on the last pitch it had.
    for (auto& v : voices)
        if (const auto* note = held.find (v.heldNote))
            v.heldPitch = held.pitchOf (*note);
}

/** Semitones between the note the singer means and the one that a voice should sing. */
double HarmonyDevice::intervalFor (std::size_t i, double note) const
{
    const int distance = (int) std::lround (setting (i, interval));

    switch ((int) values[mode])
    {
        case steps:     return key.scale.stepsFrom ((int) std::lround (note), key.root, distance) - note;
        case played:    return voices[i].heldPitch - note;
        default:                    return distance;
    }
}

void HarmonyDevice::updateVoices (bool isFirst)
{
    const double seconds = input.pitch().hop() / sampleRate, loose = values[loosen] * 0.01;
    const auto& history = input.history();

    for (std::size_t i = 0; i < numVoices; ++i)
    {
        auto& v = voices[i];
        const double late = loose * mostLateness * (0.5 + 0.5 * v.lateness.advance ((float) (0.6 * seconds)));
        const double wander = loose * mostWander * v.wander.advance ((float) (1.3 * seconds));
        v.delay.setTarget (lineReach + (setting (i, delay) * 0.001 + late) * sampleRate);
        if (isFirst) v.delay.snap (v.delay.targetValue());
        if (isFirst) v.nowDelay = v.delay.targetValue();
        v.delayStep = (v.delay.next() - v.nowDelay) / input.pitch().hop();
        if (isFirst || history.isEmpty()) continue;

        // The grains that are begun next lie about half the latency ahead of the ones that are heard.
        const auto entry = history.at ((double) input.sound().written() - PsolaVoice::latency (input.pitch()) * 0.6);
        const double interval = intervalFor (i, entry.note);
        v.motion = { .share = 1, .semitones = interval + wander + setting (i, detune) * 0.01, .formantSemitones = setting (i, formant) };

        const bool isHeard = v.left.targetValue() + v.right.targetValue() > 0.0f && history.newest().isVoiced;
        v.shown.store (isHeard ? (float) (entry.note + interval) : -1.0f, std::memory_order_relaxed);
    }
}

void HarmonyDevice::process (Block& block)
{
    const bool isOtherKey = block.transport.keyRoot != song.keyRoot || block.transport.keyNotes != song.keyNotes;
    song = block.transport;
    if (isOtherKey) applyParameters();

    events = block.events;
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
    takeEvents (block.numSamples);
}

void HarmonyDevice::processChunk (EffectFrame::Chunk& chunk)
{
    for (int done = 0; done < chunk.numSamples;)
    {
        takeEvents (chunk.start + done + 1);
        int length = std::min (chunk.numSamples - done, input.untilReading());
        if (! events.empty()) length = std::min (length, events.front().sampleOffset - chunk.start - done);
        input.write (chunk.audio[0] + done, chunk.audio[1] + done, length);
        render (chunk, done, length);
        done += length;

        if (input.update (settings, {})) updateVoices (false);
    }
}

void HarmonyDevice::render (const EffectFrame::Chunk& chunk, int start, int numSamples)
{
    float* const left = chunk.audio[0] + start;
    float* const right = chunk.audio[1] + start;
    const double time = (double) (input.sound().written() - numSamples - (latency - lineReach));
    Ramp speech;

    for (int n = 0; n < numSamples; ++n)
    {
        const float gain = leadGain.next();
        left[n] = gain * chunk.dry[0][start + n];
        right[n] = gain * chunk.dry[1][start + n];

        // The voices are a few samples ahead of the lead before they go through their delays.
        const auto now = input.sound().frame ((std::int64_t) time + n);
        speech[n] = 0.5f * speechGain.next() * (now.left + now.right);
    }

    for (auto& v : voices)
    {
        const bool isSilent = ! v.left.isMoving() && ! v.right.isMoving() && v.left.targetValue() == 0.0f && v.right.targetValue() == 0.0f;

        if (isSilent)
        {
            // It can come in again in the middle of a note.
            v.singer.reset();
            v.entry.snap (0.0f);
        }
        else
        {
            v.entry.setTarget (1.0f);
        }

        Ramp sungLeft, sungRight, rest;
        rest.values.fill (0);
        sungLeft.values.fill (0);
        sungRight.values.fill (0);
        if (! isSilent) v.singer.render (input, v.motion, time, numSamples, sungLeft.data(), sungRight.data(), rest.data());

        for (int n = 0; n < numSamples; ++n)
        {
            v.line.push (v.entry.next() * (0.5f * (sungLeft[n] + sungRight[n]) + rest[n] * speech[n]));
            const float y = v.line.read (v.nowDelay);
            v.nowDelay += v.delayStep;
            left[n] += v.left.next() * y;
            right[n] += v.right.next() * y;
        }
    }
}
}
