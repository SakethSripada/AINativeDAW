#include "dsp/synth/SynthEngine.h"
#include <utility>

namespace daw::dsp::polysynth
{
namespace p = parameter;

void SynthEngine::handle (const NoteEvent& e)
{
    using Type = NoteEvent::Type;

    switch (e.type)
    {
        case Type::on:              return noteOn (e);
        case Type::off:             return noteOff (e);
        case Type::slide:           return slide (e);
        case Type::pitchBend:       bendTarget = e.bendSemitones; return;

        case Type::channelPressure: pressureTarget = e.value; return;
        case Type::wheel:           wheelTarget = e.value; return;
        case Type::noteBend:
        case Type::pressure:
        case Type::timbre:          return express (e);

        case Type::allOff:
            heldNotes.clear();
            voices.forEachSounding ([] (Voice& voice) { voice.release (0); });
            return;
    }
}

void SynthEngine::noteOn (const NoteEvent& e)
{
    const bool overlaps = ! heldNotes.isEmpty();
    const auto playMode = patch.choice<PlayMode> (p::playMode);
    const auto glideMode = patch.choice<GlideMode> (p::glideMode);
    heldNotes.press (e);

    if (playMode != PlayMode::poly && overlaps && soloVoice != nullptr && soloVoice->isHeld())
    {
        const auto& chosen = heldNotes.chosen (patch.choice<NotePriority> (p::notePriority));

        if (chosen.noteId == e.noteId)
            moveVoice (*soloVoice, chosen);

        return;
    }

    if (playMode != PlayMode::poly && soloVoice != nullptr && soloVoice->isActive())
        soloVoice->fadeOut (fadeSamples());

    const bool shouldGlide = glideMode == GlideMode::always || (glideMode == GlideMode::legato && overlaps);
    startVoice (e, shouldGlide ? lastPitch : (double) e.pitch);
}

void SynthEngine::noteOff (const NoteEvent& e)
{
    heldNotes.release (e.noteId);

    if (patch.choice<PlayMode> (p::playMode) != PlayMode::poly && soloVoice != nullptr && soloVoice->isHeld()
        && soloVoice->noteId() == e.noteId && ! heldNotes.isEmpty())
    {
        moveVoice (*soloVoice, heldNotes.chosen (patch.choice<NotePriority> (p::notePriority)));

        // The key may have a voice of its own from before the play mode changed.
        voices.forEachSounding ([&] (Voice& voice)
        {
            if (&voice != soloVoice && voice.noteId() == e.noteId)
                voice.release (e.velocity);
        });
        return;
    }

    voices.forEachSounding ([&] (Voice& voice)
    {
        if (voice.noteId() == e.noteId)
            voice.release (e.velocity);
    });
}

void SynthEngine::slide (const NoteEvent& e)
{
    // A key that is down but not heard comes back at its new pitch.
    if (auto* key = heldNotes.find (e.noteId))
        key->pitch = e.pitch;

    voices.forEachSounding ([&] (Voice& voice)
    {
        if (voice.noteId() == e.noteId)
        {
            voice.moveTo ((double) e.pitch, std::llround ((double) e.slideSeconds * context.sampleRate), 0.01 * (double) patch.value (p::glideCurve));
            lastPitch = (double) e.pitch;
        }
    });
}

void SynthEngine::express (const NoteEvent& e)
{
    if (e.type == NoteEvent::Type::noteBend)
        heldNotes.bend (e);

    voices.forEachSounding ([&] (Voice& voice)
    {
        if (voice.noteId() != e.noteId)
            return;

        if (e.type == NoteEvent::Type::noteBend)        voice.expression.bend = e.bendSemitones;
        else if (e.type == NoteEvent::Type::pressure)   voice.expression.pressure = e.value;
        else                                            voice.expression.timbre = e.value;
    });
}

void SynthEngine::startVoice (const NoteEvent& e, double glideFrom)
{
    // Nobody hears a bend on its way while nothing sounds.
    if (! isPlaying()) jumpToTargets();

    auto& voice = voices.claim (std::min (patch.whole (p::voices), voiceLimit()), fadeSamples());
    voice.start ({ e.noteId, e.pitch, e.velocity, e.pan, e.bendSemitones, std::exchange (isOddNote, ! isOddNote) }, glideFrom, ((std::uint64_t) random.bits() << 32) | random.bits());
    soloVoice = &voice;

    if (glideFrom != (double) e.pitch)
        glideTo (voice, (double) e.pitch);

    lastPitch = (double) e.pitch;
}

/** Gives the sounding voice of the single-voice modes to another key. */
void SynthEngine::moveVoice (Voice& voice, const NoteEvent& e)
{
    voice.setNoteId (e.noteId);
    voice.expression = { e.bendSemitones };

    if (patch.choice<PlayMode> (p::playMode) == PlayMode::mono)
        voice.retrigger();

    if (patch.choice<GlideMode> (p::glideMode) == GlideMode::off)
        voice.moveTo ((double) e.pitch, 0, 0);
    else
        glideTo (voice, (double) e.pitch);

    lastPitch = (double) e.pitch;
}

void SynthEngine::glideTo (Voice& voice, double pitch)
{
    double seconds = (double) patch.value (p::glideTime) * 0.001;

    if (patch.whole (p::glideScaling) == 1)
        seconds *= std::abs (pitch - voice.targetPitch()) / 12.0;

    voice.moveTo (pitch, std::llround (seconds * context.sampleRate), 0.01 * (double) patch.value (p::glideCurve));
}
}
