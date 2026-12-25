#include <algorithm>
#include <atomic>
#include <chrono>
#include <clap/clap.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

/** Two plugins that answer with plain numbers, so that tests can tell what reached them.

    Test Tone plays a constant for each key that is held: 0.1 times its Level on the first output, and the
    same on the second output "Low" for keys below 60. Tuning adds to the level, 0.01 for each semitone.

    Test Echo is late by 64 samples. It adds what comes into its second input, and its "Bar" output says
    where it is in the song. It has both only after the host chose its second layout. Its state holds a
    number that no parameter shows, "secret".

    With the shape Square, Test Tone gets a third parameter, "Width". At its end the plugin sets its own Level
    to 50 %, with zeros for the note in the event as some frameworks do.

    A file called crash..., hang... or fussy... misbehaves when it is opened, and with TEST_CLAP_CRASHES in the environment
    every plugin does when it is made. */
namespace
{
enum ParamId : clap_id { level = 7, shape = 11, bypass = 13, secretUp = 17 };

struct Param { clap_id id; const char* name; const char* module; double min, max, initial; std::uint32_t flags; };

constexpr Param widthParam { 23, "Width", "Main", 0, 1, 0.25, CLAP_PARAM_IS_AUTOMATABLE };
constexpr Param toneParams[] { { level, "Level", "Main", 0, 2, 1, CLAP_PARAM_IS_AUTOMATABLE },
                               { shape, "Shape", "Main", 0, 2, 0, CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM }, widthParam };
constexpr Param echoParams[] { { level, "Level", "Out", 0, 2, 1, CLAP_PARAM_IS_AUTOMATABLE },
                               { bypass, "Bypass", "", 0, 1, 0, CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_BYPASS },
                               { secretUp, "Next secret", "", 0, 1, 0, CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED } };

constexpr const char* toneFeatures[] { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, nullptr };
constexpr const char* echoFeatures[] { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_DELAY, nullptr };
constexpr clap_plugin_descriptor descriptors[] {
    { CLAP_VERSION_INIT, "com.example.tone", "Test Tone", "Test Company", "", "", "", "1.0", "Plays constants", toneFeatures },
    { CLAP_VERSION_INIT, "com.example.echo", "Test Echo", "Test Company", "", "", "", "1.0", "Is late", echoFeatures } };

struct Plugin
{
    clap_plugin plugin {};
    const clap_host* host = nullptr;
    bool isTone = false, hasWidth = false, hasExtraPorts = false, wantsHalf = false;
    double values[3] {};
    int secret = 0;
    double tuning = 0;
    std::vector<int> held;
    std::vector<float> line[2];
    std::size_t place = 0;

    static constexpr std::uint32_t lateness = 64;

    const Param* begin() const              { return isTone ? std::begin (toneParams) : std::begin (echoParams); }
    std::uint32_t count() const             { return isTone ? (hasWidth ? 3 : 2) : std::size (echoParams); }

    int placeOf (clap_id id) const
    {
        for (std::uint32_t i = 0; i < count(); ++i) if (begin()[i].id == id) return (int) i;
        return -1;
    }

    void take (const clap_event_header& e)
    {
        if (e.type == CLAP_EVENT_PARAM_VALUE)
        {
            const auto& p = reinterpret_cast<const clap_event_param_value&> (e);
            if (const int i = placeOf (p.param_id); i >= 0) values[i] = p.value;
            if (p.param_id == secretUp && p.value > 0.5) ++secret;
            if (p.param_id == widthParam.id && p.value > 0.99) wantsHalf = true;
            if (p.param_id == shape && (p.value > 1.5) != hasWidth) host->request_callback (host);
        }
        else if (e.type == CLAP_EVENT_NOTE_ON)
        {
            held.push_back (reinterpret_cast<const clap_event_note&> (e).key);
        }
        else if (e.type == CLAP_EVENT_NOTE_OFF || e.type == CLAP_EVENT_NOTE_CHOKE)
        {
            const int key = reinterpret_cast<const clap_event_note&> (e).key;
            held.erase (std::remove_if (held.begin(), held.end(), [=] (int k) { return key < 0 || k == key; }), held.end());
        }
        else if (e.type == CLAP_EVENT_NOTE_EXPRESSION)
        {
            const auto& x = reinterpret_cast<const clap_event_note_expression&> (e);
            if (x.expression_id == CLAP_NOTE_EXPRESSION_TUNING) tuning = x.value;
        }
    }
};

void tellLevel (Plugin& s, const clap_output_events* out)
{
    if (! std::exchange (s.wantsHalf, false)) return;
    s.values[0] = 0.5;
    const clap_event_param_value e { { sizeof (e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }, level, nullptr, 0, 0, 0, 0, 0.5 };
    out->try_push (out, &e.header);
}

Plugin& self (const clap_plugin* p)         { return *static_cast<Plugin*> (p->plugin_data); }

//==============================================================================
bool CLAP_ABI init (const clap_plugin*)     { return true; }
void CLAP_ABI destroy (const clap_plugin* p) { delete &self (p); }

bool CLAP_ABI activate (const clap_plugin* p, double, std::uint32_t, std::uint32_t)
{
    for (auto& l : self (p).line) l.assign (Plugin::lateness, 0.0f);
    self (p).place = 0;
    return true;
}

void CLAP_ABI deactivate (const clap_plugin*)       {}
bool CLAP_ABI startProcessing (const clap_plugin*)  { return true; }
void CLAP_ABI stopProcessing (const clap_plugin*)   {}
void CLAP_ABI reset (const clap_plugin* p)          { self (p).held.clear(); }

clap_process_status CLAP_ABI process (const clap_plugin* p, const clap_process* c)
{
    if (const auto* when = std::getenv ("TEST_CLAP_CRASHES"); when != nullptr && std::string (when) == "playing") *static_cast<volatile int*> (nullptr) = 1;
    auto& s = self (p);
    std::uint32_t next = 0;
    const auto numEvents = c->in_events->size (c->in_events);

    for (std::uint32_t i = 0; i < c->frames_count; ++i)
    {
        for (; next < numEvents && c->in_events->get (c->in_events, next)->time <= i; ++next) s.take (*c->in_events->get (c->in_events, next));

        if (s.isTone)
        {
            const auto low = (float) std::count_if (s.held.begin(), s.held.end(), [] (int k) { return k < 60; });
            for (int channel = 0; channel < 2; ++channel)
            {
                c->audio_outputs[0].data32[channel][i] = (float) ((0.1 * s.values[0] + 0.01 * s.tuning) * (double) s.held.size());
                c->audio_outputs[1].data32[channel][i] = (float) (0.1 * s.values[0]) * low;
            }
        }
        else
        {
            for (int channel = 0; channel < 2; ++channel)
            {
                auto& late = s.line[channel][s.place];
                const float in = c->audio_inputs[0].data32[channel][i] + (s.hasExtraPorts ? c->audio_inputs[1].data32[channel][i] : 0.0f);
                c->audio_outputs[0].data32[channel][i] = late * (s.values[1] > 0.5 ? 1.0f : (float) s.values[0]);
                late = in;
            }

            if (s.hasExtraPorts) c->audio_outputs[1].data32[0][i] = (float) c->transport->song_pos_beats / (float) CLAP_BEATTIME_FACTOR;
            s.place = (s.place + 1) % Plugin::lateness;
        }
    }

    for (; next < numEvents; ++next) s.take (*c->in_events->get (c->in_events, next));
    tellLevel (s, c->out_events);
    return CLAP_PROCESS_CONTINUE;
}

void CLAP_ABI onMainThread (const clap_plugin* p)
{
    auto& s = self (p);
    s.hasWidth = s.isTone && s.values[1] > 1.5;
    static_cast<const clap_host_params*> (s.host->get_extension (s.host, CLAP_EXT_PARAMS))->rescan (s.host, CLAP_PARAM_RESCAN_ALL);
}

//==============================================================================
void setPort (clap_audio_port_info& info, clap_id id, const char* name, std::uint32_t channels, bool isMain)
{
    info = {};
    info.id = id;
    std::snprintf (info.name, sizeof (info.name), "%s", name);
    info.channel_count = channels;
    info.flags = isMain ? CLAP_AUDIO_PORT_IS_MAIN : 0;
    info.port_type = channels == 2 ? CLAP_PORT_STEREO : CLAP_PORT_MONO;
    info.in_place_pair = CLAP_INVALID_ID;
}

constexpr clap_plugin_audio_ports audioPorts
{
    [] (const clap_plugin* p, bool isInput) -> std::uint32_t { return self (p).isTone ? (isInput ? 0 : 2) : self (p).hasExtraPorts ? 2 : 1; },
    [] (const clap_plugin* p, std::uint32_t i, bool isInput, clap_audio_port_info* info)
    {
        if (self (p).isTone)    setPort (*info, i, i == 0 ? "Main" : "Low", 2, i == 0);
        else if (isInput)       setPort (*info, i, i == 0 ? "Main" : "Sidechain", 2, i == 0);
        else                    setPort (*info, i, i == 0 ? "Main" : "Bar", i == 0 ? 2 : 1, i == 0);
        return true;
    }
};

constexpr clap_plugin_audio_ports_config layouts
{
    [] (const clap_plugin* p) -> std::uint32_t { return self (p).isTone ? 0 : 2; },
    [] (const clap_plugin*, std::uint32_t i, clap_audio_ports_config* config)
    {
        *config = { i, "", i + 1, i + 1, true, 2, CLAP_PORT_STEREO, true, 2, CLAP_PORT_STEREO };
        return true;
    },
    [] (const clap_plugin* p, clap_id id) { return self (p).hasExtraPorts = id == 1, true; }
};

constexpr clap_plugin_note_ports notePorts
{
    [] (const clap_plugin* p, bool isInput) -> std::uint32_t { return isInput && self (p).isTone ? 1 : 0; },
    [] (const clap_plugin*, std::uint32_t, bool, clap_note_port_info* info)
    {
        *info = { 0, CLAP_NOTE_DIALECT_CLAP, CLAP_NOTE_DIALECT_CLAP, "Notes" };
        return true;
    }
};

constexpr clap_plugin_latency latency { [] (const clap_plugin* p) -> std::uint32_t { return self (p).isTone ? 0 : Plugin::lateness; } };

constexpr const char* shapes[] { "Sine", "Saw", "Square" };

constexpr clap_plugin_params params
{
    [] (const clap_plugin* p) -> std::uint32_t { return self (p).count(); },
    [] (const clap_plugin* p, std::uint32_t i, clap_param_info* info)
    {
        const auto& param = self (p).begin()[i];
        *info = {};
        info->id = param.id;
        info->flags = param.flags;
        info->min_value = param.min;
        info->max_value = param.max;
        info->default_value = param.initial;
        std::snprintf (info->name, sizeof (info->name), "%s", param.name);
        std::snprintf (info->module, sizeof (info->module), "%s", param.module);
        return true;
    },
    [] (const clap_plugin* p, clap_id id, double* value)
    {
        const int i = self (p).placeOf (id);
        if (i >= 0) *value = self (p).values[i];
        return i >= 0;
    },
    [] (const clap_plugin*, clap_id id, double value, char* text, std::uint32_t size)
    {
        if (id == shape) std::snprintf (text, size, "%s", shapes[std::clamp ((int) value, 0, 2)]);
        else             std::snprintf (text, size, "%.0f %%", value * 100.0);
        return true;
    },
    [] (const clap_plugin*, clap_id id, const char* text, double* value)
    {
        if (id == shape) return false;
        *value = std::atof (text) / 100.0;
        return true;
    },
    [] (const clap_plugin* p, const clap_input_events* in, const clap_output_events* out)
    {
        for (std::uint32_t i = 0; i < in->size (in); ++i) self (p).take (*in->get (in, i));
        tellLevel (self (p), out);
    }
};

struct Saved { double values[3]; int secret; };

constexpr clap_plugin_state state
{
    [] (const clap_plugin* p, const clap_ostream* out)
    {
        const auto& s = self (p);
        const Saved saved { { s.values[0], s.values[1], s.values[2] }, s.secret };
        return out->write (out, &saved, sizeof (saved)) == (std::int64_t) sizeof (saved);
    },
    [] (const clap_plugin* p, const clap_istream* in)
    {
        auto& s = self (p);
        Saved saved {};
        if (in->read (in, &saved, sizeof (saved)) != (std::int64_t) sizeof (saved)) return false;
        std::copy (std::begin (saved.values), std::end (saved.values), s.values);
        s.secret = saved.secret;
        return true;
    }
};

const void* CLAP_ABI extension (const clap_plugin*, const char* id)
{
    const std::string name (id);
    if (name == CLAP_EXT_AUDIO_PORTS)   return &audioPorts;
    if (name == CLAP_EXT_NOTE_PORTS)    return &notePorts;
    if (name == CLAP_EXT_AUDIO_PORTS_CONFIG) return &layouts;
    if (name == CLAP_EXT_LATENCY)       return &latency;
    if (name == CLAP_EXT_PARAMS)        return &params;
    if (name == CLAP_EXT_STATE)         return &state;
    return nullptr;
}

//==============================================================================
constexpr clap_plugin_factory factory
{
    [] (const clap_plugin_factory*) -> std::uint32_t { return std::size (descriptors); },
    [] (const clap_plugin_factory*, std::uint32_t i) { return &descriptors[i]; },
    [] (const clap_plugin_factory*, const clap_host* host, const char* id) -> const clap_plugin*
    {
        for (auto& d : descriptors)
            if (std::string (d.id) == id)
            {
                if (const auto* when = std::getenv ("TEST_CLAP_CRASHES"); when != nullptr && std::string (when) != "playing") std::abort();
                auto* made = new Plugin();
                made->host = host;
                made->isTone = &d == descriptors;
                for (int i = 0; i < 3; ++i) made->values[i] = made->begin()[i].initial;
                made->plugin = { &d, made, init, destroy, activate, deactivate, startProcessing, stopProcessing, reset, process, extension, onMainThread };
                return &made->plugin;
            }

        return nullptr;
    }
};

bool CLAP_ABI open (const char* path)
{
    const std::string file (path);
    const auto name = file.substr (file.find_last_of ("/\\") + 1);
    if (name.starts_with ("crash")) std::abort();
    if (name.starts_with ("hang")) for (;;) std::this_thread::sleep_for (std::chrono::seconds (1));
    return ! name.starts_with ("fussy");
}
}

extern "C" CLAP_EXPORT const clap_plugin_entry clap_entry;
const clap_plugin_entry clap_entry { CLAP_VERSION_INIT, open, [] {}, [] (const char* id) -> const void* { return std::string (id) == CLAP_PLUGIN_FACTORY_ID ? &factory : nullptr; } };
