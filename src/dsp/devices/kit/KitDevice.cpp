#include "dsp/devices/kit/KitDevice.h"

namespace daw::dsp
{
using namespace kit;

namespace
{
using D = drum::Parameter;

/** Where a setting of a pad goes in its drum. */
constexpr std::array<D, choke> drumParameters { D::model, D::transpose, D::length, D::snap, D::body, D::noise, D::brightness, D::drive, D::pan, D::level };
}

KitDevice::KitDevice()
{
    for (std::size_t i = 0; i < parameterTable().size(); ++i) setParameter (i, parameterTable()[i].defaultValue);
}

void KitDevice::prepare (const Setup& setup)
{
    for (auto& d : drums) d.prepare (setup);
    gain.prepare (setup.sampleRate, 0.01);
    gain.snap (gain.targetValue());
}

void KitDevice::reset()
{
    for (auto& d : drums) d.reset();
    gain.snap (gain.targetValue());
}

void KitDevice::setParameter (std::size_t index, float value)
{
    if (index < numPads * numPerPad)
    {
        const auto pad = index / numPerPad, which = index % numPerPad;
        if (which == choke) { chokes[pad] = (int) std::lround (value); return; }
        drums[pad].setParameter (drumParameters[which], value);
    }
    else if (index == out)
    {
        gain.setTarget (value <= parameterTable()[out].min ? 0.0f : dbToGain (value));
        return;
    }
    else
    {
        for (std::size_t i = 0; i < numPads; ++i)
            drums[i].setParameter (index == velocity ? D::velocity : index == variation ? D::variation : index == width ? D::width : D::tune, value);
    }

    double longest = 0;
    for (auto& d : drums) longest = std::max (longest, d.tailSeconds());
    tail.store (longest, std::memory_order_relaxed);
}

void KitDevice::process (Block& block)
{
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

void KitDevice::render (float* left, float* right, int numSamples)
{
    constexpr int size = 64;

    for (int start = 0; start < numSamples; start += size)
    {
        const int n = std::min (size, numSamples - start);
        std::array<float, size> l {}, r {}, gains;
        Block part { l.data(), r.data(), n };
        for (auto& d : drums) if (d.isSounding()) d.process (part);
        gain.fill (gains.data(), n);

        for (int i = 0; i < n; ++i)
        {
            left[start + i] += l[(std::size_t) i] * gains[(std::size_t) i];
            right[start + i] += r[(std::size_t) i] * gains[(std::size_t) i];
        }
    }
}

void KitDevice::send (DrumDevice& drum, NoteEvent event)
{
    event.sampleOffset = 0;
    Block nothing { nullptr, nullptr, 0 };
    nothing.events = { &event, 1 };
    drum.process (nothing);
}

void KitDevice::handle (const NoteEvent& event)
{
    using Type = NoteEvent::Type;

    if (event.type == Type::allOff || event.type == Type::pitchBend)
    {
        for (auto& d : drums) send (d, event);
        return;
    }

    if (event.type != Type::on) return;                         // drums ring out by themselves

    const int key = (int) std::lround (event.pitch), pad = padForKey (key);
    if (pad < 0) return;

    if (const int group = chokes[(std::size_t) pad]; group > 0)
        for (std::size_t i = 0; i < numPads; ++i)
            if ((int) i != pad && chokes[i] == group) send (drums[i], { Type::allOff });

    // On its key a drum has its natural pitch.
    auto hit = event;
    hit.pitch = 60.0f + event.pitch - (float) key;
    send (drums[(std::size_t) pad], hit);
}
}
