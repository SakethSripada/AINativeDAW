#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/midi/midi.h>
#include <lv2/patch/patch.h>
#include <lv2/urid/urid.h>
#include <cstdint>
#include <cstring>

/** Plugins that answer with plain numbers, so that tests can tell what reached them.

    Test Gain multiplies by its port Gain and by Depth, a parameter that has no port. It is late by 32 samples,
    and says so only while it runs. Switched off it is silent. Count does nothing. Test Voice plays 0.25 while a key is held.
    Test Muddle adds two inputs that its description takes for the same channel. */
namespace
{
constexpr std::uint32_t lateness = 32;

struct Plugin
{
    void* ports[6] {};
    float line[lateness] {};
    std::uint32_t place = 0;
    float depth = 1.0f;
    int held = 0;
    LV2_URID object = 0, set = 0, property = 0, value = 0, depthId = 0, number = 0, urid = 0, midi = 0;
};

LV2_Handle instantiate (const LV2_Descriptor*, double, const char*, const LV2_Feature* const* features)
{
    for (; *features != nullptr; ++features)
        if (std::strcmp ((*features)->URI, LV2_URID__map) == 0)
        {
            const auto& map = *static_cast<const LV2_URID_Map*> ((*features)->data);
            const auto id = [&] (const char* uri) { return map.map (map.handle, uri); };
            auto* made = new Plugin();
            made->object = id (LV2_ATOM__Object);
            made->set = id (LV2_PATCH__Set);
            made->property = id (LV2_PATCH__property);
            made->value = id (LV2_PATCH__value);
            made->depthId = id ("http://example.com/test/gain#depth");
            made->number = id (LV2_ATOM__Float);
            made->urid = id (LV2_ATOM__URID);
            made->midi = id (LV2_MIDI__MidiEvent);
            return made;
        }

    return nullptr;
}

void connect (LV2_Handle handle, std::uint32_t port, void* data)     { static_cast<Plugin*> (handle)->ports[port] = data; }
void cleanup (LV2_Handle handle)                                     { delete static_cast<Plugin*> (handle); }

void takeDepth (Plugin& p, const LV2_Atom& atom)
{
    const auto& message = reinterpret_cast<const LV2_Atom_Object&> (atom);
    if (atom.type != p.object || message.body.otype != p.set) return;

    const LV2_Atom* property = nullptr;
    const LV2_Atom* value = nullptr;
    lv2_atom_object_get (&message, p.property, &property, p.value, &value, 0);
    if (property != nullptr && value != nullptr && property->type == p.urid && value->type == p.number && reinterpret_cast<const LV2_Atom_URID*> (property)->body == p.depthId)
        p.depth = reinterpret_cast<const LV2_Atom_Float*> (value)->body;
}

void runGain (LV2_Handle handle, std::uint32_t samples)
{
    auto& p = *static_cast<Plugin*> (handle);
    const auto* in = static_cast<const float*> (p.ports[0]);
    auto* out = static_cast<float*> (p.ports[1]);

    LV2_ATOM_SEQUENCE_FOREACH (static_cast<const LV2_Atom_Sequence*> (p.ports[4]), event) takeDepth (p, event->body);
    *static_cast<float*> (p.ports[3]) = (float) lateness;

    const bool isOn = *static_cast<const float*> (p.ports[5]) > 0;

    for (std::uint32_t i = 0; i < samples; ++i)
    {
        const float now = in[i] * *static_cast<const float*> (p.ports[2]) * p.depth * (isOn ? 1.0f : 0.0f);
        out[i] = p.line[p.place];
        p.line[p.place] = now;
        p.place = (p.place + 1) % lateness;
    }
}

void runVoice (LV2_Handle handle, std::uint32_t samples)
{
    auto& p = *static_cast<Plugin*> (handle);
    auto* out = static_cast<float*> (p.ports[1]);
    std::uint32_t next = 0;
    const auto play = [&] (std::uint32_t until) { for (; next < until && next < samples; ++next) out[next] = p.held > 0 ? 0.25f : 0.0f; };

    LV2_ATOM_SEQUENCE_FOREACH (static_cast<const LV2_Atom_Sequence*> (p.ports[0]), event)
    {
        if (event->body.type != p.midi) continue;
        play ((std::uint32_t) event->time.frames);
        const auto kind = lv2_midi_message_type (reinterpret_cast<const std::uint8_t*> (event + 1));
        if (kind == LV2_MIDI_MSG_NOTE_ON) ++p.held;
        if (kind == LV2_MIDI_MSG_NOTE_OFF && p.held > 0) --p.held;
    }

    play (samples);
}

void runMuddle (LV2_Handle handle, std::uint32_t samples)
{
    auto& p = *static_cast<Plugin*> (handle);
    for (std::uint32_t i = 0; i < samples; ++i) static_cast<float*> (p.ports[2])[i] = static_cast<const float*> (p.ports[0])[i] + static_cast<const float*> (p.ports[1])[i];
}

constexpr LV2_Descriptor plugins[] {
    { "http://example.com/test/muddle", instantiate, connect, nullptr, runMuddle, nullptr, cleanup, nullptr },
    { "http://example.com/test/gain", instantiate, connect, nullptr, runGain, nullptr, cleanup, nullptr },
    { "http://example.com/test/voice", instantiate, connect, nullptr, runVoice, nullptr, cleanup, nullptr } };
}

extern "C" LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor (std::uint32_t index)
{
    return index < 3 ? plugins + index : nullptr;
}
