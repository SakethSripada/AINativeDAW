#include "Bass808.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace bass808;

namespace
{
constexpr double stealSeconds = 0.0015;
constexpr double allOffSeconds = 0.003;
}

std::unique_ptr<Processor> Bass808Device::create()      { return std::unique_ptr<Processor> (new Bass808Device()); }

Bass808Device::Bass808Device()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameterTable[i].defaultValue;

    updateTail();
}

void Bass808Device::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    reset();
}

void Bass808Device::reset()
{
    voices.reset();
    held.clear();
    bend = 0;
    hasPreviousPitch = false;
    updateControls();
}

void Bass808Device::setParameter (std::size_t index, float value)
{
    controlsChanged = controlsChanged || values[index] != value;
    values[index] = value;
    updateTail();
}

/** How long the bass can still be heard when its last note ends. */
void Bass808Device::updateTail()
{
    const bool isGated = choice<PlayMode> (mode) == PlayMode::gate;
    const double ring = isGated ? seconds (release) : seconds (attack) + seconds (hold) + seconds (decay);
    tail.store (ring + BassVoice::endFadeSeconds, std::memory_order_relaxed);
}

void Bass808Device::updateControls()
{
    using V = BassVoice;
    auto& v = controls.values;
    v[V::tuning] = values[transpose] + values[tune] * 0.01f + bend;
    v[V::punch] = values[punch];
    v[V::drop] = values[drop];
    v[V::triangle] = values[shape] * 0.01f;
    v[V::harmonics] = values[harmonics] * 0.01f;
    v[V::drive] = dbToGain (values[drive]) - 1.0f;
    v[V::tone] = 69.0f + 12.0f * std::log2 (values[tone] / 440.0f);
    v[V::keepLevel] = values[keepLevel] * 0.01f;
    v[V::gain] = values[level] <= parameterTable[level].min ? 0.0f : dbToGain (values[level]);

    controls.sampleRate = sampleRate;
    controls.punchSeconds = seconds (punchTime);
    controls.dropSeconds = seconds (dropTime);
    controls.clickLevel = 2.0 * values[click] * 0.01;           // the band-pass takes about half
    controls.clickHz = values[clickTone];
    controls.clickSeconds = seconds (clickTime);
    controls.curve = choice<Drive::Curve> (driveCurve);
    controls.amplitude = EnvelopeSettings::from ({ .attack = seconds (attack), .hold = seconds (hold), .decay = seconds (decay),
                                                   .release = seconds (release) }, 0.0, sampleRate);
    controlsChanged = false;
}

void Bass808Device::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    if (controlsChanged)
        updateControls();

    int position = 0;

    const auto renderUntil = [&] (int stop)
    {
        voices.forEachActive ([&] (BassVoice& v) { v.render (block.left + position, block.right + position, stop - position, controls); });
        position = stop;
    };

    for (auto& event : block.events)
    {
        renderUntil (std::clamp (event.sampleOffset, position, block.numSamples));
        handle (event);
    }

    renderUntil (block.numSamples);
}

void Bass808Device::handle (const NoteEvent& event)
{
    switch (event.type)
    {
        case NoteEvent::Type::on:       noteOn (event); break;
        case NoteEvent::Type::off:      noteOff (event.noteId); break;

        case NoteEvent::Type::slide:
            if (auto* voice = voices.newest())
                glideTo (*voice, event.pitch, event.slideSeconds);
            break;

        case NoteEvent::Type::pitchBend:
            bend = event.bendSemitones;
            updateControls();
            break;

        case NoteEvent::Type::noteBend:
            held.bend (event);
            if (auto* voice = voices.newest(); voice != nullptr && voice->noteId() == event.noteId)
                voice->bendTo (event.bendSemitones);
            break;

        case NoteEvent::Type::allOff:
            held.clear();
            voices.forEachSounding ([&] (BassVoice& v) { v.fadeOut ((int) (allOffSeconds * sampleRate)); });
            break;

        case NoteEvent::Type::pressure:
        case NoteEvent::Type::timbre:
        case NoteEvent::Type::channelPressure:
        case NoteEvent::Type::wheel:
            break;
    }
}

void Bass808Device::noteOn (const NoteEvent& event)
{
    const auto gliding = choice<GlideMode> (glideMode);
    const bool overlaps = ! held.isEmpty();
    held.press (event);
    auto* sounding = voices.newest();

    if (overlaps && gliding != GlideMode::off && sounding != nullptr && ! sounding->isReleased())
    {
        glideTo (*sounding, event.pitch, seconds (glideTime));
        sounding->setNoteId (event.noteId);
        sounding->bendTo (event.bendSemitones);
        return;
    }

    const bool slidesIn = gliding == GlideMode::always && hasPreviousPitch;
    const double startPitch = slidesIn ? previousPitch : event.pitch;
    const float gain = 1.0f - values[velocity] * 0.01f * (1.0f - event.velocity * event.velocity);

    if (sounding != nullptr && choice<Retrigger> (retrigger) == Retrigger::carryOn)
    {
        sounding->restart (event.noteId, startPitch, gain, controls);
        sounding->bendTo (event.bendSemitones);
    }
    else
    {
        sounding = &voices.claim (1, (int) (stealSeconds * sampleRate));
        sounding->start (event.noteId, startPitch, event.bendSemitones, gain, values[phase] / 360.0, controls);
    }

    if (slidesIn)
        glideTo (*sounding, event.pitch, seconds (glideTime));

    previousPitch = event.pitch;
    hasPreviousPitch = true;
}

void Bass808Device::noteOff (std::int32_t noteId)
{
    held.release (noteId);
    auto* sounding = voices.newest();

    if (sounding == nullptr || sounding->noteId() != noteId)
        return;

    if (! held.isEmpty() && choice<GlideMode> (glideMode) != GlideMode::off)
    {
        glideTo (*sounding, held.latest().pitch, seconds (glideTime));
        sounding->setNoteId (held.latest().noteId);
        sounding->bendTo (held.latest().bendSemitones);
    }
    else if (choice<PlayMode> (mode) == PlayMode::gate)
    {
        sounding->release (controls);
    }
}

void Bass808Device::glideTo (BassVoice& voice, double pitch, double duration)
{
    voice.glideTo (pitch, duration, sampleRate, values[glideCurve] * 0.01f);
    previousPitch = pitch;
}
}
