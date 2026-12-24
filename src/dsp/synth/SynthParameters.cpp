#include "dsp/synth/SynthParameters.h"
#include "dsp/control/Lfo.h"
#include "dsp/core/Math.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/synth/LaneFilter.h"

namespace daw::dsp::polysynth
{
namespace
{
namespace p = parameter;

constexpr std::string_view playModes[] { "Poly", "Mono", "Legato" };
constexpr std::string_view priorities[] { "Last", "Lowest", "Highest" };
constexpr std::string_view glideModes[] { "Off", "Legato", "Always" };
constexpr std::string_view glideScalings[] { "Fixed time", "Per octave" };
constexpr std::string_view routings[] { "Serial", "Parallel" };
constexpr std::string_view lfoShapes[] { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Sample and hold", "Smooth random", "Curve" };
constexpr std::string_view lfoModes[] { "Trigger", "Free", "One shot", "Envelope" };
constexpr std::string_view lfoSyncs[] { "Hertz", "Tempo" };
}

TableBuilder::TableBuilder()
{
    globals();
    sources();

    const auto each = [this] (int count, const char* id, const char* name, auto&& add)
    {
        for (int i = 0; i < count; ++i)
        {
            section (id + std::to_string (i + 1), name + std::to_string (i + 1));
            add (i);
        }
    };

    each (numFilters, "filter", "Filter ", [this] (int) { filter(); });
    each (numEnvelopes, "env", "Envelope ", [this] (int i) { envelope (i); });
    each (numLfos, "lfo", "LFO ", [this] (int) { lfo(); });
    each (numModSlots, "mod", "Connection ", [this] (int)
    {
        number ("amount", "amount", 0, 200, 100, Unit::percent, "How much of the connection with this number applies: 100 is as it is written.");
    });

    section ({}, {});
    texts();
    pitchDestination ({}, "None");
    pitchDestination ("pitch", "Pitch");
    destination (p::outputLevel);

    for (int i = 0; i < numFilters; ++i)
        for (auto d : { p::cutoff, p::resonance, p::drive, p::morph, p::mix })
            destination (p::of (i, d));

    for (int i = 0; i < numEnvelopes; ++i)
        for (auto d : { p::attack, p::decay, p::sustain, p::release })
            destination (p::of (i, d));

    for (int i = 0; i < numLfos; ++i)
        destination (p::of (i, p::rate));
}

ParameterTable TableBuilder::finish()       { return std::move (table); }
std::string_view TableBuilder::keep (std::string text)      { return table.strings.emplace_back (std::move (text)); }

void TableBuilder::section (const std::string& id, const std::string& name)
{
    idPrefix = id.empty() ? id : id + ".";
    namePrefix = name.empty() ? name : name + " ";
}

void TableBuilder::add (ParameterInfo info, bool isStepped)
{
    info.id = keep (idPrefix + std::string (info.id));
    info.name = keep (namePrefix + std::string (info.name));
    table.info.push_back (info);
    table.isStepped.push_back (isStepped);
}

void TableBuilder::number (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
{
    add ({ id, name, min, max, value, unit, Scale::linear, {}, text }, false);
}

void TableBuilder::logarithmic (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
{
    add ({ id, name, min, max, value, unit, Scale::logarithmic, {}, text }, false);
}

void TableBuilder::whole (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
{
    add ({ id, name, min, max, value, unit, Scale::linear, {}, text }, true);
}

void TableBuilder::choice (std::string_view id, std::string_view name, std::span<const std::string_view> choices, int value, std::string_view text)
{
    add ({ id, name, 0, (float) choices.size() - 1, (float) value, Unit::none, Scale::linear, choices, text }, true);
}

void TableBuilder::destination (int index)
{
    const auto& info = table.info[(std::size_t) index];
    table.destinations.push_back ({ info.id, info.name, index });
}

void TableBuilder::pitchDestination (std::string_view id, std::string_view name)
{
    table.destinations.push_back ({ keep (std::string (id)), keep (std::string (name)), -1 });
}

void TableBuilder::text (DataInfo info)
{
    info.id = keep (idPrefix + std::string (info.id));
    info.name = keep (namePrefix + std::string (info.name));
    table.data.push_back (info);
}

void TableBuilder::globals()
{
    whole ("voices", "Voices", 1, maxVoices, 16, Unit::none, "The most notes that sound at once before the least important is replaced.");
    choice ("mode", "Play mode", playModes, 0, "Poly plays chords. Mono plays one note and restarts it. Legato slides between overlapping notes without a restart.");
    choice ("priority", "Note priority", priorities, 0, "Which held key sounds in the mono and legato modes.");
    number ("velocity", "Velocity amount", 0, 100, 60, Unit::percent, "How much softer a gentle note is than a hard one.");
    number ("level", "Level", -24, 24, 0, Unit::decibels, "Overall loudness.");
    choice ("glideMode", "Glide", glideModes, 1, "When a new note slides from the last one: never, only while another key is held, or always.");
    number ("glideTime", "Glide time", 0, 5000, 0, Unit::milliseconds, "How long a slide between notes takes.");
    number ("glideCurve", "Glide curve", -100, 100, 0, Unit::percent, "Shape of slides: negative starts slowly, positive starts fast.");
    choice ("glideScaling", "Glide scaling", glideScalings, 0, "Whether every slide takes the glide time, or that long for each octave.");
    choice ("filter.routing", "Filter routing", routings, 0, "Serial feeds filter 1 into filter 2. Parallel runs them side by side.");

    for (int i = 1; i <= numMacros; ++i)
        number ("macro" + std::to_string (i), "Macro " + std::to_string (i), 0, 100, 0, Unit::percent,
                "A knob for the modulation matrix, to move several settings at once.");
}

void TableBuilder::filter()
{
    choice ("on", "on", common::offOn, 0, "Turns the filter on.");
    choice ("type", "type", filterTypeNames, 1, "What the filter removes and its character.");
    logarithmic ("cutoff", "cutoff", 10, 22000, 20000, Unit::hertz, "The frequency the filter works at.");
    number ("resonance", "resonance", 0, 100, 0, Unit::percent, "Emphasis at the cutoff. Near the top the ladder, diode and analog types whistle on their own.");
    number ("drive", "drive", 0, 36, 0, Unit::decibels, "Pushes the filter into warm saturation.");
    number ("morph", "morph", 0, 100, 0, Unit::percent, "Sweeps Morph from low to high pass, Formant through the vowels, and dulls the comb types.");
    number ("keyTracking", "key tracking", 0, 200, 0, Unit::percent, "How far the cutoff follows the played pitch. At 100 it stays in tune.");
    number ("mix", "mix", 0, 100, 100, Unit::percent, "Balance between the unfiltered and filtered sound.");
}

void TableBuilder::envelope (int index)
{
    const float shortest = 0.0001f;
    logarithmic ("delay", "delay", shortest, 10, shortest, Unit::seconds, "Wait before the attack. The lowest setting is none.");
    logarithmic ("attack", "attack", shortest, 30, 0.0005f, Unit::seconds, "Time to rise to full level.");
    logarithmic ("hold", "hold", shortest, 10, shortest, Unit::seconds, "Time spent at full level. The lowest setting is none.");
    logarithmic ("decay", "decay", 0.001f, 30, 0.3f, Unit::seconds, "Time to fall to the sustain level.");
    number ("sustain", "sustain", silentDb, 0, index == 0 ? 0 : silentDb, Unit::decibels, "Level while the note is held. The lowest setting is silent.");
    logarithmic ("release", "release", 0.001f, 30, 0.05f, Unit::seconds, "Time to fall to silence after the note ends.");
    number ("attackCurve", "attack curve", -100, 100, 0, Unit::percent, "Shape of the attack: negative starts slowly, positive starts fast.");
    number ("decayCurve", "decay curve", -100, 100, 0, Unit::percent, "Shape of the decay and release: -100 is a straight line, higher falls faster at first.");
}

void TableBuilder::lfo()
{
    choice ("shape", "shape", lfoShapes, 0, "The movement. Curve follows points of your own.");
    choice ("mode", "mode", lfoModes, 0, "Trigger restarts with each note, Free runs on, One shot and Envelope play once.");
    choice ("sync", "sync", lfoSyncs, 0, "Whether the speed is set in hertz or in note lengths.");
    logarithmic ("rate", "rate", 0.01f, 100, 1, Unit::hertz, "Speed when not synced to the tempo. Connections to it move a synced speed as well, but not that of a free LFO.");
    choice ("length", "length", LfoLength::names, noteLengthIndex ("1/4"), "Length of one cycle when synced to the tempo.");
    number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the shape it starts.");
    logarithmic ("delay", "delay", 0.001f, 10, 0.001f, Unit::seconds, "Wait before the movement starts. The lowest setting is none.");
    logarithmic ("rise", "rise", 0.001f, 10, 0.001f, Unit::seconds, "Time for the movement to reach full depth. The lowest setting is none.");
    number ("smoothing", "smoothing", 0, 200, 0, Unit::milliseconds, "Rounds off corners and jumps.");
}

void TableBuilder::texts()
{
    text ({ "connections", "Connections", DataInfo::Kind::text,
            "What moves what, and how far in the target's own unit, separated by commas. After the amount can follow via and a second source that scales it, and curve -100% to 100%.",
            "LFO 1 > filter1.cutoff 2oct, Envelope 2 > pitch 12st via Velocity curve 30%" });
    text ({ "macroNames", "Macro names", DataInfo::Kind::text, "What the eight macros are called, separated by commas.", "Tone, Movement" });

    for (int i = 1; i <= numLfos; ++i)
        text ({ keep ("lfo" + std::to_string (i) + ".curve"), keep ("LFO " + std::to_string (i) + " curve"), DataInfo::Kind::curve,
                "One cycle of the shape Curve: places from 0 to 1 with values from -1 to 1. ~.5 bends the way to the next point, _ holds.", "0=1~-.5 1/2=-.2_ .75=1 1=-1" });
}

void TableBuilder::sources()
{
    const auto numbered = [this] (std::string_view name, int count)
    {
        for (int i = 1; i <= count; ++i)
            table.sourceNames.push_back (keep (std::string (name) + " " + std::to_string (i)));
    };

    table.sourceNames.push_back ("None");
    numbered ("Envelope", numEnvelopes);
    numbered ("LFO", numLfos);
    numbered ("Macro", numMacros);
    table.sourceNames.insert (table.sourceNames.end(), { "Velocity", "Note", "Random", "Pressure", "Timbre", "Mod wheel",
                                                         "Release velocity", "Random 2", "Alternate" });
}

float toNormal (const ParameterInfo& p, float value)
{
    if (p.scale == Scale::logarithmic)
        return std::log (value / p.min) / std::log (p.max / p.min);

    return (value - p.min) / (p.max - p.min);
}

float fromNormal (const ParameterInfo& p, float normal)
{
    if (p.scale == Scale::logarithmic)
        return p.min * std::pow (p.max / p.min, normal);

    return p.min + normal * (p.max - p.min);
}
}
