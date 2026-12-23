#include "DrumDevice.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace drum;

namespace
{
constexpr double cutSeconds = 0.003;        // a hit cut off by another
constexpr double releaseSeconds = 0.03;     // the end of a note in gate mode
}

DrumDevice::DrumDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameterTable[i].defaultValue;
}

void DrumDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    gain.prepare (sampleRate, 0.01);
    pan.prepare (sampleRate, 0.01);
    reset();
}

void DrumDevice::reset()
{
    voices.reset();
    bend = 0;
    hits = 0;
    updateMix();
    gain.snap (gain.targetValue());
    pan.snap (pan.targetValue());
}

void DrumDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    if (index == Parameter::level || index == Parameter::pan) updateMix();
}

void DrumDevice::updateMix()
{
    const float db = values[Parameter::level];
    gain.setTarget (db <= parameterTable[Parameter::level].min ? 0.0f : dbToGain (db));
    pan.setTarget (values[Parameter::pan] * 0.01f);
}

void DrumDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    int position = 0;

    const auto renderUntil = [&] (int stop)
    {
        render (block.left + position, block.right + position, stop - position);
        position = stop;
    };

    for (auto& event : block.events)
    {
        renderUntil (std::clamp (event.sampleOffset, position, block.numSamples));
        handle (event);
    }

    renderUntil (block.numSamples);
}

void DrumDevice::render (float* left, float* right, int numSamples)
{
    constexpr int size = 64;

    for (int start = 0; start < numSamples; start += size)
    {
        const int n = std::min (size, numSamples - start);
        std::array<float, size> l {}, r {}, gains, pans;
        voices.forEachActive ([&] (DrumVoice& v) { v.render (l.data(), r.data(), n, bend); });
        gain.fill (gains.data(), n);
        pan.fill (pans.data(), n);

        // The far side fades and the near side stays, so a drum in the middle keeps its level.
        for (int i = 0; i < n; ++i)
        {
            left[start + i] += l[(std::size_t) i] * gains[(std::size_t) i] * std::min (1.0f, 1.0f - pans[(std::size_t) i]);
            right[start + i] += r[(std::size_t) i] * gains[(std::size_t) i] * std::min (1.0f, 1.0f + pans[(std::size_t) i]);
        }
    }
}

void DrumDevice::handle (const NoteEvent& event)
{
    const auto fadeAll = [&] (double seconds, auto&& applies)
    {
        voices.forEachSounding ([&] (DrumVoice& v) { if (applies (v)) v.fadeOut ((int) (seconds * sampleRate)); });
    };

    switch (event.type)
    {
        case NoteEvent::Type::on:
            noteOn (event);
            break;

        case NoteEvent::Type::off:
            if ((PlayMode) std::lround (values[Parameter::mode]) == PlayMode::gate)
                fadeAll (releaseSeconds, [&] (auto& v) { return v.noteId() == event.noteId; });
            break;

        case NoteEvent::Type::slide:
            if (auto* voice = voices.newest())
                voice->glideTo (event.pitch + values[Parameter::transpose] + values[Parameter::tune] * 0.01, std::llround (event.slideSeconds * sampleRate));
            break;

        case NoteEvent::Type::pitchBend:
            bend = event.bendSemitones;
            break;

        case NoteEvent::Type::allOff:
            fadeAll (cutSeconds, [] (auto&) { return true; });
            break;

        case NoteEvent::Type::noteBend:
        case NoteEvent::Type::pressure:
        case NoteEvent::Type::timbre:
        case NoteEvent::Type::channelPressure:
        case NoteEvent::Type::wheel:
            break;
    }
}

void DrumDevice::noteOn (const NoteEvent& event)
{
    using P = Parameter;
    const double variation = values[P::variation] * 0.01;
    auto vary = [&, index = std::uint64_t { 0 }] (double amount) mutable { return variation * amount * Random::hash (hits, index++); };

    // A soft hit is duller as well as quieter, which is most of what tells the ear it was soft.
    const double softness = values[P::velocity] * 0.01 * (1.0 - event.velocity * event.velocity);

    Shape shape;
    shape.length = values[P::length] * 0.01 * std::exp2 (vary (0.3));
    shape.snap = values[P::snap] * 0.02 * (1.0 - 0.5 * softness);
    shape.body = values[P::body] * 0.02;
    shape.noise = values[P::noise] * 0.02 * (1.0 + vary (0.3));
    shape.brightness = values[P::brightness] * 0.015 - 0.6 * softness + vary (0.3);
    shape.driveDb = values[P::drive];

    DrumVoice::Hit hit;
    hit.noteId = event.noteId;
    hit.pitch = event.pitch + values[P::transpose] + values[P::tune] * 0.01 + vary (0.4);
    hit.gain = (1.0 - softness) * std::exp2 (vary (0.25));
    hit.pan = event.pan;
    hit.width = values[P::width] * 0.01;
    hit.seed = variation > 0.0 ? hits + 2 : 1;

    voices.claim (1, (int) (cutSeconds * sampleRate)).start (makeRecipe ((Model) std::lround (values[P::model]), shape), hit, sampleRate);
    ++hits;
}
}
