#include "PluginKinds.h"

namespace daw::plugins
{
namespace
{
struct KindInfo
{
    PluginKind kind;
    const char* name;
    std::vector<const char*> words;         // that a category has as a word or the beginning of one
};

/** The first that fits counts, so what says most stands first: "Fx|Dynamics|Distortion" is a compressor
    with color, and "instrument|synthesizer|drum" makes drums. */
const std::vector<KindInfo>& kinds()
{
    static const std::vector<KindInfo> list
    {
        { PluginKind::drums,        "Drums",        { "drum" } },
        { PluginKind::sampler,      "Samplers",     { "sampler" } },
        { PluginKind::reverb,       "Reverb",       { "reverb" } },
        { PluginKind::delay,        "Delay",        { "delay", "echo" } },
        { PluginKind::equalizer,    "Equalizers",   { "eq", "equalizer", "equaliser", "multieq", "paraeq" } },
        { PluginKind::dynamics,     "Dynamics",     { "dynamics", "compressor", "limiter", "expander", "gate", "transient", "de-esser", "deesser", "envelope", "mastering" } },
        { PluginKind::pitch,        "Pitch",        { "pitch", "vocoder", "formant" } },
        { PluginKind::distortion,   "Distortion",   { "distortion", "saturat", "waveshaper", "amplifier", "simulator", "bitcrush", "glitch" } },
        { PluginKind::modulation,   "Modulation",   { "modulat", "chorus", "flanger", "phaser", "tremolo", "ring", "frequency-shifter" } },
        { PluginKind::filter,       "Filters",      { "filter", "lowpass", "highpass", "bandpass", "comb", "allpass" } },
        { PluginKind::stereo,       "Stereo",       { "spatial", "stereo-", "surround", "ambisonic", "up-downmix" } },
        { PluginKind::analyzer,     "Analyzers",    { "analy", "meter", "scope" } },
        { PluginKind::tool,         "Tools",        { "tools", "utility", "generator", "network", "mixer", "restoration", "constant", "function", "converter" } }
    };

    return list;
}

constexpr const char* instruments = "Instruments", *noteEffects = "Note effects", *others = "Other effects";
}

PluginKind kindOf (const juce::PluginDescription& d)
{
    const auto parts = juce::StringArray::fromTokens (d.category.toLowerCase(), "|, ", {});
    const auto has = [&] (const std::vector<const char*>& words)
    {
        return std::any_of (words.begin(), words.end(), [&] (auto* word)
        {
            return std::any_of (parts.begin(), parts.end(), [&] (auto& part) { return juce::String (word).length() < 3 ? part == word : part.startsWith (word); });
        });
    };

    if (parts.contains ("note-effect") || parts.contains ("midi") || parts.contains ("midiplugin")) return PluginKind::noteEffect;

    for (auto& k : kinds())
    {
        const bool isForNotes = k.kind == PluginKind::drums || k.kind == PluginKind::sampler;
        if (isForNotes == d.isInstrument && has (k.words)) return k.kind;
    }

    return d.isInstrument ? PluginKind::instrument : PluginKind::other;
}

juce::String nameOf (PluginKind kind)
{
    if (kind == PluginKind::instrument) return instruments;
    if (kind == PluginKind::noteEffect) return noteEffects;
    for (auto& k : kinds()) if (k.kind == kind) return k.name;
    return others;
}

const std::vector<PluginKind>& allPluginKinds()
{
    static const std::vector<PluginKind> all { PluginKind::instrument, PluginKind::sampler, PluginKind::drums, PluginKind::noteEffect, PluginKind::equalizer, PluginKind::dynamics,
                                               PluginKind::reverb, PluginKind::delay, PluginKind::distortion, PluginKind::modulation, PluginKind::filter, PluginKind::pitch,
                                               PluginKind::stereo, PluginKind::analyzer, PluginKind::tool, PluginKind::other };
    return all;
}
}
