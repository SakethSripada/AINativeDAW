#include "ScaleDevice.h"
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr std::string_view modeNames[] { "Nearest", "Up", "Down", "Leave Out" };

constexpr ParameterInfo table[]
{
    keysetting::follow,
    keysetting::root,
    keysetting::scale,
    common::choice ("mode", "Outside Notes", modeNames, 0, "Where a note goes that isn't in the key."),
    { .id = "transpose", .name = "Transpose", .min = -14, .max = 14, .defaultValue = 0, .description = "Moves every note by steps of the scale: 2 is a third up." },
    common::toggle ("bypass", "Bypass", false, "Passes the notes on as they are."),
};

static_assert (std::size (table) == ScaleDevice::numParameters);
}

ScaleDevice::ScaleDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
}

std::span<const ParameterInfo> ScaleDevice::parameters() const  { return table; }

void ScaleDevice::reset()
{
    scheduler.reset();
    families.clear();
}

std::optional<int> ScaleDevice::fitted (int pitch, const keysetting::Key& key, Mode mode)
{
    if (key.scale.contains (pitch, key.root)) return pitch;

    switch (mode)
    {
        case Mode::nearest: return key.scale.nearest (pitch, key.root);
        case Mode::up:      while (! key.scale.contains (pitch, key.root)) ++pitch; return pitch;
        case Mode::down:    while (! key.scale.contains (pitch, key.root)) --pitch; return pitch;
        case Mode::drop:    break;
    }

    return {};
}

/** What is between the keys stays: a note 20 cents sharp is still 20 cents sharp. */
std::optional<float> ScaleDevice::target (float pitch, const keysetting::Key& key) const
{
    const int whole = (int) std::lround (pitch);
    const auto inKey = fitted (whole, key, (Mode) std::lround (values[mode]));
    if (! inKey) return {};
    return (float) key.scale.stepsFrom (*inKey, key.root, (int) std::lround (values[transpose])) + pitch - (float) whole;
}

void ScaleDevice::processNotes (Block& block, NoteOutput& output)
{
    const auto key = keysetting::keyFor (block.transport, values[follow] > 0.5f, (int) std::lround (values[root]), (int) std::lround (values[scale]));

    for (auto& e : block.events)
    {
        switch (e.type)
        {
            case NoteEvent::Type::on:
                if (const auto pitch = target (e.pitch, key)) families.start (e, *pitch, e.velocity, 0);
                break;

            case NoteEvent::Type::off:
                families.release (e);
                break;

            case NoteEvent::Type::allOff:
                scheduler.endAll (e.sampleOffset, output);
                families.clear();
                break;

            default:
                families.change (e, [&] (const NoteEvent& slide, float interval) { return target (slide.pitch, key).value_or (slide.pitch + interval); });
                break;
        }
    }

    scheduler.send (block.numSamples, output);
}
}
