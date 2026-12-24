#include "Sampler.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace sampler;

std::unique_ptr<Processor> SamplerDevice::create()      { return std::unique_ptr<Processor> (new SamplerDevice()); }

SamplerDevice::SamplerDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameterTable[i].defaultValue;
}

void SamplerDevice::prepare (const Setup& setup)
{
    SincTable::shared();
    sampleRate = setup.sampleRate;
    controlsChanged = true;
    reset();
}

void SamplerDevice::reset()
{
    voices.forEachActive ([] (Voice& v) { v.samples.reset(); });
    voices.reset();
    held.clear();
    presses.fill (0);
    bend = 0;
    hasPreviousPitch = false;
    regionChanged = false;
    updateControls();
}

void SamplerDevice::setParameter (std::size_t index, float value)
{
    if (values[index] == value)
        return;

    values[index] = value;
    controlsChanged = true;
    regionChanged = regionChanged || index == end || (index >= loopMode && index <= loopCrossfade);
}

std::span<const MeterInfo> SamplerDevice::meters() const
{
    static constexpr MeterInfo table[] { { "position", "Position", Unit::percent } };
    return table;
}

void SamplerDevice::updateControls()
{
    using V = SampleVoice;
    static constexpr LfoShape shapes[] { LfoShape::sine, LfoShape::triangle, LfoShape::sawDown, LfoShape::square, LfoShape::sampleAndHold };
    static_assert (std::size (shapes) == std::size (lfoShapes));
    const auto seconds = [&] (Parameter p) { return values[p] * 0.001; };
    auto& v = controls.values;

    controls.sampleRate = sampleRate;
    v[V::tuning] = values[transpose] + values[tune] * 0.01f + bend;
    v[V::gain] = values[level] <= parameterTable[level].min ? 0.0f : dbToGain (values[level]);
    v[V::pan] = values[pan] * 0.01f;
    v[V::cutoff] = 69.0f + 12.0f * std::log2 (values[cutoff] / 440.0f);
    v[V::resonance] = values[resonance] * 0.01f;
    v[V::keyTracking] = values[keyTracking] * 0.01f;
    v[V::filterEnvelope] = values[filterAmount];
    v[V::pitchEnvelope] = values[pitchAmount];
    controls.filter = choice<VoiceFilter::Type> (filterType);

    for (std::size_t i = 0; i < 2; ++i)
    {
        const auto first = i == 0 ? lfo1Rate : lfo2Rate;
        const float amount = values[first + 3] * 0.01f;
        const auto lfoTarget = choice<LfoTarget> ((Parameter) (first + 2));
        auto& lfo = controls.lfos[i];
        lfo.shape = shapes[choice<std::size_t> ((Parameter) (first + 1))];
        lfo.cyclesPerSample = values[first] / sampleRate;
        lfo.smoothing = 0.0015 * sampleRate;                // or the corners of saws and squares would click

        // Squared, so that small vibratos have room on the control.
        v[V::lfoPitch + i] = lfoTarget == LfoTarget::pitch ? amount * amount * 12.0f : 0.0f;
        v[V::lfoCutoff + i] = lfoTarget == LfoTarget::cutoff ? amount * 48.0f : 0.0f;
        v[V::lfoVolume + i] = lfoTarget == LfoTarget::volume ? amount : 0.0f;
        v[V::lfoPan + i] = lfoTarget == LfoTarget::pan ? amount : 0.0f;
    }

    controls.amplitude = EnvelopeSettings::from ({ .attack = seconds (attack), .hold = seconds (hold), .decay = seconds (decay),
                                                   .release = seconds (release) }, values[sustain] * 0.01, sampleRate);
    controls.filterShape = EnvelopeSettings::from ({ .attack = seconds (filterAttack), .decay = seconds (filterDecay),
                                                     .release = seconds (filterRelease) }, values[filterSustain] * 0.01, sampleRate);
    controls.pitchShape = EnvelopeSettings::from ({ .attack = seconds (pitchAttack), .decay = seconds (pitchDecay) }, 0.0, sampleRate);
    controlsChanged = false;
}

SampleRegion SamplerDevice::regionFor (const SampleZone& zone, bool reversed) const
{
    const auto frames = (double) std::max<std::int64_t> (1, zone.buffer->numFrames());
    const double loopFrom = zone.loop ? (double) zone.loop->start / frames : values[loopStart] * 0.01;
    const double loopTo = zone.loop ? (double) zone.loop->end / frames : values[loopEnd] * 0.01;
    const auto mode = choice<LoopMode> (loopMode);
    const auto loop = mode == LoopMode::off ? SampleRegion::Loop::off
                    : mode == LoopMode::pingPong ? SampleRegion::Loop::pingPong : SampleRegion::Loop::forward;

    return SampleRegion::make (*zone.buffer, loop, reversed, values[start] * 0.01, values[end] * 0.01,
                               loopFrom, loopTo, values[loopCrossfade] * 0.001 * zone.buffer->sampleRate());
}

void SamplerDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    samples.update();

    if (controlsChanged)
        updateControls();

    if (std::exchange (regionChanged, false))
        voices.forEachSounding ([&] (Voice& v) { v.setRegion (regionFor (*v.zone, v.region().reverse), sampleRate); });

    int position = 0;

    const auto renderUntil = [&] (int stop)
    {
        voices.forEachActive ([&] (Voice& v)
        {
            v.render (block.left + position, block.right + position, stop - position, controls);

            if (! v.isActive())
                v.samples.reset();
        });
        position = stop;
    };

    for (auto& event : block.events)
    {
        renderUntil (std::clamp (event.sampleOffset, position, block.numSamples));
        handle (event);
    }

    renderUntil (block.numSamples);

    const auto* newest = voices.newest();
    playhead.store (newest != nullptr ? (float) (100.0 * newest->sourceFrame() / (double) newest->region().numFrames) : 0.0f,
                    std::memory_order_relaxed);
}

void SamplerDevice::handle (const NoteEvent& event)
{
    switch (event.type)
    {
        case NoteEvent::Type::on:       noteOn (event); break;
        case NoteEvent::Type::off:      noteOff (event.noteId); break;
        case NoteEvent::Type::slide:    slide (event); break;

        case NoteEvent::Type::pitchBend:
            bend = event.bendSemitones;
            updateControls();
            break;

        case NoteEvent::Type::noteBend:
            held.bend (event);
            voices.forEachSounding ([&] (Voice& v) { if (v.noteId() == event.noteId) v.bendTo (event.bendSemitones); });
            break;

        case NoteEvent::Type::allOff:
            held.clear();
            voices.forEachSounding ([&] (Voice& v) { v.fadeOut (fadeSamples()); });
            break;

        case NoteEvent::Type::pressure:
        case NoteEvent::Type::timbre:
        case NoteEvent::Type::channelPressure:
        case NoteEvent::Type::wheel:
            break;
    }
}

void SamplerDevice::noteOn (const NoteEvent& event)
{
    const auto voicing = choice<VoiceMode> (voiceMode);
    const auto gliding = choice<GlideMode> (glideMode);
    const bool overlaps = ! held.isEmpty();
    const int key = std::clamp ((int) std::lround (event.pitch), 0, 127);
    held.press (event);

    const bool shouldGlide = hasPreviousPitch && (gliding == GlideMode::always
                                || (gliding == GlideMode::legato && voicing != VoiceMode::poly && overlaps));

    if (voicing == VoiceMode::legato && overlaps)
    {
        bool bent = false;

        voices.forEachSounding ([&] (Voice& v)
        {
            if (v.isReleased())
                return;

            v.glideTo (event.pitch, shouldGlide ? values[glideTime] * 0.001 : 0.0, sampleRate, values[glideCurve] * 0.01f);
            v.setNoteId (event.noteId);
            v.bendTo (event.bendSemitones);
            bent = true;
        });

        if (bent)
        {
            previousPitch = event.pitch;
            return;
        }
    }

    const auto* map = samples.latest().get();

    if (map == nullptr || stopIfToggled (key))
        return;

    if (voicing != VoiceMode::poly)
        voices.forEachSounding ([&] (Voice& v) { v.fadeOut (fadeSamples()); });

    const auto press = presses[(std::size_t) key]++;
    std::array<const SampleZone*, 16> matching {};      // layers beyond this are not played
    std::size_t numMatching = 0;

    for (auto& zone : map->zones)
        if (zone.buffer != nullptr && zone.buffer->numFrames() > 0 && key >= zone.lowKey && key <= zone.highKey
             && event.velocity >= zone.lowVelocity && event.velocity <= zone.highVelocity
             && (int) (press % (std::uint32_t) std::max (1, zone.roundRobinLength)) == zone.roundRobinPosition
             && numMatching < matching.size())
            matching[numMatching++] = &zone;

    // Choke everything first, so that layers of this note can't cut each other.
    for (auto* zone : std::span (matching).first (numMatching))
        if (const int group = zone->chokeGroup > 0 ? zone->chokeGroup : (int) std::lround (values[chokeGroup]); group > 0)
            voices.forEachSounding ([&] (Voice& v) { if (v.chokeGroup == group) v.fadeOut (fadeSamples()); });

    for (auto* zone : std::span (matching).first (numMatching))
        startZone (*zone, event, shouldGlide);

    previousPitch = event.pitch;
    hasPreviousPitch = true;
}

void SamplerDevice::startZone (const SampleZone& zone, const NoteEvent& event, bool shouldGlide)
{
    const bool reversed = values[reverse] >= 0.5f;
    const float amount = values[velocity] * 0.01f;
    const float normal = values[normalise] >= 0.5f && zone.buffer->peak() > 0.0f ? 1.0f / zone.buffer->peak() : 1.0f;

    SampleVoice::Note note;
    note.buffer = zone.buffer.get();
    note.region = regionFor (zone, reversed);
    note.id = event.noteId;
    note.root = zone.root.value_or (values[root]);
    note.pitch = shouldGlide ? previousPitch : event.pitch;
    note.tuning = zone.tuning;
    note.bend = event.bendSemitones;
    note.gain = zone.gain * normal * (1.0f - amount * (1.0f - event.velocity * event.velocity));
    note.pan = zone.pan + event.pan;

    auto& voice = voices.claim ((int) std::lround (values[sampler::voices]), fadeSamples());
    voice.samples = samples.latest();
    voice.zone = &zone;
    voice.key = std::clamp ((int) std::lround (event.pitch), 0, 127);
    voice.chokeGroup = zone.chokeGroup > 0 ? zone.chokeGroup : (int) std::lround (values[chokeGroup]);
    voice.start (note, controls);

    if (shouldGlide)
        voice.glideTo (event.pitch, values[glideTime] * 0.001, sampleRate, values[glideCurve] * 0.01f);
}

bool SamplerDevice::stopIfToggled (int key)
{
    if (choice<PlayMode> (mode) != PlayMode::toggle)
        return false;

    bool stopped = false;

    voices.forEachSounding ([&] (Voice& v)
    {
        if (v.key == key && ! v.isReleased())
        {
            v.release (false, controls);
            stopped = true;
        }
    });

    return stopped;
}

void SamplerDevice::noteOff (std::int32_t noteId)
{
    held.release (noteId);
    const bool returns = choice<VoiceMode> (voiceMode) == VoiceMode::legato && ! held.isEmpty();
    const auto looping = choice<LoopMode> (loopMode);
    const auto playing = choice<PlayMode> (mode);

    voices.forEachSounding ([&] (Voice& v)
    {
        if (v.noteId() != noteId)
            return;

        if (returns)
        {
            const double seconds = choice<GlideMode> (glideMode) == GlideMode::off ? 0.0 : values[glideTime] * 0.001;
            v.glideTo (held.latest().pitch, seconds, sampleRate, values[glideCurve] * 0.01f);
            v.setNoteId (held.latest().noteId);
            v.bendTo (held.latest().bendSemitones);
            previousPitch = held.latest().pitch;
        }
        else if (playing != PlayMode::toggle)
        {
            // A one-shot loop would otherwise never stop.
            if (looping == LoopMode::untilRelease)
                v.release (true, controls);
            else if (playing == PlayMode::gate || looping != LoopMode::off)
                v.release (false, controls);
        }
    });
}

void SamplerDevice::slide (const NoteEvent& event)
{
    const bool isMono = choice<VoiceMode> (voiceMode) != VoiceMode::poly;

    voices.forEachSounding ([&] (Voice& v)
    {
        if (isMono || v.noteId() == event.noteId)
        {
            v.glideTo (event.pitch, event.slideSeconds, sampleRate, values[glideCurve] * 0.01f);
            previousPitch = event.pitch;
        }
    });
}
}
