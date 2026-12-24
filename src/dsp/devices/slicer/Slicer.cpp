#include "Slicer.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace slicer;

std::unique_ptr<Processor> SlicerDevice::create()       { return std::unique_ptr<Processor> (new SlicerDevice()); }

SlicerDevice::SlicerDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameterTable[i].defaultValue;
}

DataResult SlicerDevice::prepareData (std::size_t, std::string_view text) const
{
    DataResult result;
    result.data = SliceEdits::parse (text, result.error);
    return result;
}

void SlicerDevice::setData (std::size_t, std::shared_ptr<const PreparedData> data)
{
    edits.publish (std::static_pointer_cast<const SliceEdits> (std::move (data)));
}

void SlicerDevice::prepare (const Setup& setup)
{
    SincTable::shared();
    sampleRate = setup.sampleRate;
    reset();
}

void SlicerDevice::reset()
{
    voices.forEachActive ([] (Voice& v) { v.source.reset(); });
    voices.reset();
    bend = 0;
    updateControls();
}

void SlicerDevice::setParameter (std::size_t index, float value)
{
    if (values[index] == value)
        return;

    values[index] = value;
    controlsChanged = true;
    slicesChanged = slicesChanged || index <= minLength;
}

std::span<const MeterInfo> SlicerDevice::meters() const
{
    static constexpr MeterInfo table[] { { "position", "Position", Unit::percent } };
    return table;
}

void SlicerDevice::updateControls()
{
    using V = SampleVoice;
    auto& v = controls.values;
    controls.sampleRate = sampleRate;
    v[V::tuning] = values[pitch] + values[tune] * 0.01f + bend;
    v[V::gain] = values[level] <= parameterTable[level].min ? 0.0f : dbToGain (values[level]);
    v[V::pan] = values[pan] * 0.01f;
    v[V::cutoff] = 69.0f + 12.0f * std::log2 (values[cutoff] / 440.0f);
    v[V::resonance] = values[resonance] * 0.01f;
    controls.filter = (VoiceFilter::Type) (int) std::lround (values[filterType]);
    controls.amplitude = EnvelopeSettings::from ({ .release = values[fadeOut] * 0.001 }, 1.0, sampleRate);
    controlsChanged = false;
}

void SlicerDevice::updateSpeed (double beatsPerMinute)
{
    const auto* source = sources.latest().get();
    const bool follows = values[followTempo] >= 0.5f && source != nullptr && source->beatsPerMinute > 0.0 && beatsPerMinute > 0.0;
    controls.speed = follows ? beatsPerMinute / source->beatsPerMinute : 1.0;
}

void SlicerDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    slicesChanged = sources.update() || slicesChanged;
    slicesChanged = edits.update() || slicesChanged;

    if (std::exchange (slicesChanged, false))
    {
        const auto settings = sliceSettings (values);
        slices = sources.latest() ? findSlices (*sources.latest(), settings, edits.latest() ? *edits.latest() : noEdits) : SliceList {};
    }

    if (controlsChanged)
        updateControls();

    updateSpeed (block.transport.beatsPerMinute);
    int position = 0;

    const auto renderUntil = [&] (int stop)
    {
        voices.forEachActive ([&] (Voice& v)
        {
            v.render (block.left + position, block.right + position, stop - position, controls);

            if (! v.isActive())
                v.source.reset();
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

void SlicerDevice::handle (const NoteEvent& event)
{
    switch (event.type)
    {
        case NoteEvent::Type::on:
            noteOn (event);
            break;

        case NoteEvent::Type::off:
            if ((PlayMode) (int) std::lround (values[playMode]) == PlayMode::gate)
                voices.forEachSounding ([&] (Voice& v) { if (v.noteId() == event.noteId) v.release (false, controls); });
            break;

        // A key names a slice, so a slide bends the slice by the distance between the two keys.
        case NoteEvent::Type::slide:
            voices.forEachSounding ([&] (Voice& v) { if (v.noteId() == event.noteId) v.glideTo (event.pitch, event.slideSeconds, sampleRate, 0); });
            break;

        case NoteEvent::Type::pitchBend:
            bend = event.bendSemitones;
            updateControls();
            break;

        case NoteEvent::Type::noteBend:
            voices.forEachSounding ([&] (Voice& v) { if (v.noteId() == event.noteId) v.bendTo (event.bendSemitones); });
            break;

        case NoteEvent::Type::allOff:
            voices.forEachSounding ([&] (Voice& v) { v.fadeOut (fadeSamples()); });
            break;

        case NoteEvent::Type::pressure:
        case NoteEvent::Type::timbre:
        case NoteEvent::Type::channelPressure:
        case NoteEvent::Type::wheel:
            break;
    }
}

void SlicerDevice::noteOn (const NoteEvent& event)
{
    const long key = std::lround (event.pitch), index = key - std::lround (values[baseNote]);

    if (index < 0 || index >= (long) slices.size())
        return;

    const auto& source = *sources.latest();
    const auto slice = slices[(std::size_t) index];
    const auto numFrames = source.audio->numFrames();
    const bool playsThrough = (PlayMode) (int) std::lround (values[playMode]) == PlayMode::through;

    SliceEdits::Tweak tweak;

    for (auto& t : (edits.latest() ? *edits.latest() : noEdits).tweaks)
        if (const auto frame = std::llround (t.seconds * source.audio->sampleRate()); frame >= slice.start && frame < slice.end)
            tweak = t;

    const bool reversed = tweak.reverse != (values[reverse] >= 0.5f);
    const float amount = values[velocity] * 0.01f;

    SampleVoice::Note note;
    note.buffer = source.audio.get();
    note.region.numFrames = numFrames;
    note.region.reverse = reversed;
    note.region.begin = reversed ? numFrames - slice.end : slice.start;
    note.region.end = playsThrough ? numFrames : reversed ? numFrames - slice.start : slice.end;
    note.id = event.noteId;
    note.root = (double) key;
    note.pitch = event.pitch;                                   // a fractional part detunes the slice
    note.tuning = tweak.semitones;
    note.bend = event.bendSemitones;
    note.gain = dbToGain (tweak.decibels) * (1.0f - amount * (1.0f - event.velocity * event.velocity));
    note.pan = tweak.pan + event.pan;
    note.fadeInSeconds = values[fadeIn] * 0.001f;
    note.fadeOutSeconds = values[fadeOut] * 0.001f;

    if (values[choke] >= 0.5f)
        voices.forEachSounding ([&] (Voice& v) { v.fadeOut (fadeSamples()); });

    auto& voice = voices.claim ((int) std::lround (values[slicer::voices]), fadeSamples());
    voice.source = sources.latest();
    voice.start (note, controls);
}
}
