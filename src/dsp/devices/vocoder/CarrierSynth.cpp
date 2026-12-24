#include "CarrierSynth.h"
#include "dsp/core/Math.h"
#include <utility>

namespace daw::dsp
{
namespace
{
constexpr double attackSeconds = 0.004, releaseSeconds = 0.06, stealSeconds = 0.003;

/** With this, three notes are about as loud as a voice. */
constexpr float noteGain = 0.18f;
}

void CarrierSynth::prepare (double rate)
{
    sampleRate = rate;
    kernel = fastestOscillatorKernel();
    const auto& tables = FactoryTables::shared();
    const auto tableNamed = [&] (std::string_view name)
    {
        return &tables.table ((int) (std::find (FactoryTables::names.begin(), FactoryTables::names.end(), name) - FactoryTables::names.begin()));
    };

    const auto* basic = tableNamed ("Basic shapes");
    const auto* pulses = tableNamed ("Pulse width");
    configs = { UnisonOscillator::Config { basic, Warp::off, 3 }, { basic, Warp::off, 3 }, { pulses, Warp::off, 3 } };
    positions = { 0.0f, (float) FactoryTables::square / (float) (basic->numFrames() - 1), 0.75f };
    reset();
}

void CarrierSynth::reset()
{
    voices.reset();
    phases = Random (3);
    hiss = Random (7);
    lastPitch = -1;
    wheel = 0;
    hasPlayed = false;
    numIdle = 0;
}

CarrierSynth::Voice& CarrierSynth::start (double pitch, float velocity, const Settings& s)
{
    auto& v = voices.claim (maxNotes, 1);
    v = {};
    v.isOn = v.isHeld = true;
    v.velocity = velocity;
    v.oscillator.start (configs[(std::size_t) s.wave], 0.0f, 1.0f, phases);
    v.pitch.jumpTo (s.glideSeconds > 0 && lastPitch >= 0 ? lastPitch : pitch);
    v.pitch.glideTo (pitch, (std::int64_t) (s.glideSeconds * sampleRate), 0);
    lastPitch = pitch;
    return v;
}

void CarrierSynth::handle (const NoteEvent& e, const Settings& s)
{
    const auto forNote = [&] (auto&& change) { voices.forEachSounding ([&] (Voice& v) { if (! v.isIdle && v.noteId == e.noteId) change (v); }); };

    switch (e.type)
    {
        case NoteEvent::Type::on:
        {
            hasPlayed = true;
            auto& v = start (e.pitch, 0.35f + 0.65f * e.velocity, s);
            v.noteId = e.noteId;
            v.bend = e.bendSemitones;
            break;
        }

        case NoteEvent::Type::off:          forNote ([] (Voice& v) { v.isHeld = false; }); break;
        case NoteEvent::Type::slide:        forNote ([&] (Voice& v) { v.pitch.glideTo (e.pitch, (std::int64_t) (e.slideSeconds * sampleRate), 0); }); break;
        case NoteEvent::Type::noteBend:     forNote ([&] (Voice& v) { v.bend = e.bendSemitones; }); break;
        case NoteEvent::Type::pitchBend:    wheel = e.bendSemitones; break;
        case NoteEvent::Type::allOff:       voices.forEachSounding ([] (Voice& v) { if (! v.isIdle) v.isHeld = false; }); break;
        default:                            break;
    }
}

void CarrierSynth::updateIdle (const Settings& s)
{
    const int wanted = hasPlayed ? 0 : s.numIdle;
    if (wanted == numIdle && std::equal (idle.begin(), idle.begin() + wanted, s.idlePitches.begin())) return;

    voices.forEachSounding ([] (Voice& v) { if (v.isIdle) v.isHeld = false; });
    numIdle = wanted;
    idle = s.idlePitches;
    const double before = lastPitch;
    lastPitch = -1;
    for (int i = 0; i < wanted; ++i) start (idle[(std::size_t) i], 0.85f, s).isIdle = true;
    lastPitch = before;
}

void CarrierSynth::beginTick (Voice& v, const Settings& s)
{
    const auto& config = configs[(std::size_t) s.wave];
    if (! (v.oscillator.config() == config))
    {
        // Another wave that goes on at the same phase.
        const auto old = v.oscillator;
        v.oscillator.startFrom (old, config, phases);
    }

    const float wanted = v.isHeld ? v.velocity : 0.0f;
    const double seconds = v.isStolen ? stealSeconds : wanted > v.gain ? attackSeconds : releaseSeconds;
    const float before = v.gain;
    v.gain += (wanted - v.gain) * (float) onePoleCoefficient (seconds, sampleRate / tick);
    if (wanted == 0.0f && v.gain < 1.0e-4f) v.gain = 0;

    const double pitch = v.pitch.value() + v.bend + wheel + 12.0 * std::round (s.octave);
    UnisonOscillator::Target target;
    target.hz = pitchToHz (std::min (pitch, 127.0));
    target.gainLeft = target.gainRight = noteGain * (1.0f - s.noise) * v.gain;
    target.position = positions[(std::size_t) s.wave];
    target.spread.detuneCents = (float) s.detuneCents;

    // Copies at the same pitch would only cancel each other.
    target.spread.blend = 0.5f * std::min (1.0f, (float) s.detuneCents / 4.0f);
    target.spread.stereo = s.detuneCents > 0 ? 0.7f : 0.0f;

    if (std::exchange (v.isFresh, false))
    {
        // The first settings count at once, so it has to begin in silence.
        auto silent = target;
        silent.gainLeft = silent.gainRight = 0;
        v.oscillator.setTarget (silent, sampleRate, 20000.0, tick, true);
    }

    v.oscillator.setTarget (target, sampleRate, 20000.0, tick, true);
    v.pitch.advance (tick);
    if (before == 0.0f && v.gain == 0.0f) v.kill();
}

void CarrierSynth::render (const Settings& s, float* left, float* right, int within, int numSamples)
{
    std::fill_n (left, numSamples, 0.0f);
    std::fill_n (right, numSamples, 0.0f);

    if (within == 0)
    {
        updateIdle (s);
        voices.forEachActive ([&] (Voice& v) { beginTick (v, s); });
    }

    float loudest = 0;

    voices.forEachActive ([&] (Voice& v)
    {
        if (v.isFresh) return;                          // it starts with the next tick
        v.oscillator.render ({ left, right, numSamples }, kernel);
        loudest = std::max (loudest, v.gain);
    });

    if (s.noise > 0.0f && loudest > 0.0f)
        for (int n = 0; n < numSamples; ++n)
        {
            const float x = hiss.bipolar() * loudest * s.noise * noteGain * 1.7f;
            left[n] += x;
            right[n] += x;
        }
}
}
