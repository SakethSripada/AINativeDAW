#include "ModulatedValue.h"

namespace daw::ui
{
namespace polysynth = dsp::polysynth;
namespace source = dsp::polysynth::source;

ModulatedValue::ModulatedValue (ShownDevice& d, const ModulationMap& m) : device (d), map (m), patch (m.parameters()) { patch.prepare (rate, 1); }

void ModulatedValue::update()
{
    for (int i = 0; i < (int) map.parameters().info.size(); ++i) patch.set ((std::size_t) i, device.value (i));
    patch.settle();

    const auto* builtIn = device.builtIn();
    if (builtIn == nullptr) return;
    for (std::size_t i = 0; i < curves.size(); ++i)
    {
        const auto text = builtIn->dataText ((std::size_t) polysynth::text::lfoCurve + i);
        curves[i] = dsp::PointCurve::parse (text.empty() ? polysynth::defaultLfoCurve : std::string_view (text)).curve;
    }
}

bool ModulatedValue::isMoving (std::string_view id) const
{
    const int target = map.targetFor (id);
    return target != 0 && std::ranges::any_of (map.list(), [&] (auto& u) { return u.connection.destination == target && ! standsStill (u.connection.source); });
}

float ModulatedValue::at (std::string_view id, const SoundingNotes::Note* note) const
{
    const int target = map.targetFor (id);
    if (target == 0) return device.value (id);

    float share = 0.0f;
    for (auto& [slot, c, scale] : map.list())
        if (c.destination == target)
            share += c.amount * scale * polysynth::shaped (sourceAt (c.source, note), polysynth::curveOf (c.curve)) * (c.via == source::none ? 1.0f : sourceAt (c.via, note));
    return share == 0.0f ? device.value (id) : patch.modulated (target, share);
}

float ModulatedValue::sourceAt (int s, const SoundingNotes::Note* note) const
{
    if (standsStill (s)) return device.value (polysynth::parameter::macros + s - source::macro) * 0.01f;
    if (note == nullptr) return 0.0f;
    const auto steps = [] (double seconds) { return juce::roundToInt (juce::jlimit (0.0, 1000.0, seconds) * rate); };

    if (s >= source::envelope && s < source::lfo)
    {
        const auto settings = patch.envelope (s - source::envelope);
        dsp::Envelope envelope;
        envelope.start (settings);
        envelope.advance (steps (note->age - note->sinceRelease), settings);
        if (! note->isHeld)
        {
            envelope.release (settings);
            envelope.advance (steps (note->sinceRelease), settings);
        }
        return (float) envelope.level();
    }

    if (s >= source::lfo && s < source::macro)
    {
        const int index = s - source::lfo;
        auto settings = patch.lfo (index, device.workspace.scene.tempoAt (device.workspace.transport.position()));
        settings.curve = &curves[(std::size_t) index];
        dsp::Lfo lfo;
        lfo.start (1);
        lfo.advance (steps (note->age), settings);
        return lfo.value (settings);
    }

    if (s == source::velocity) return note->velocity;
    if (s == source::note) return juce::jlimit (-1.0f, 1.0f, (float) (note->key - 60) / 60.0f);
    return 0.0f;                                        // what only the player's hands or chance know
}
}
