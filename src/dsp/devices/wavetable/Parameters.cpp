#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/control/Lfo.h"
#include "dsp/core/Math.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/devices/wavetable/LaneFilter.h"
#include "dsp/synth/FactoryTables.h"
#include <deque>
#include <string>

namespace daw::dsp::wavetable
{
namespace
{
using Choices = std::span<const std::string_view>;

constexpr std::string_view playModes[] { "Poly", "Mono", "Legato" };
constexpr std::string_view priorities[] { "Last", "Lowest", "Highest" };
constexpr std::string_view glideModes[] { "Off", "Legato", "Always" };
constexpr std::string_view glideScalings[] { "Fixed time", "Per octave" };
constexpr std::string_view subWaves[] { "Sine", "Triangle", "Saw", "Square" };
constexpr std::string_view routes[] { "Both filters", "Filter 1", "Filter 2", "Direct" };
constexpr std::string_view routings[] { "Serial", "Parallel" };
constexpr std::string_view warps[] { "Off", "Sync", "Bend +", "Bend -", "Asymmetry", "Pulse width", "Mirror", "Quantise", "Fold" };
constexpr std::string_view modModes[] { "Off", "Phase", "Frequency", "Amplitude", "Ring" };
constexpr std::string_view modInputs[] { "Other oscillator", "Sub", "Noise" };
constexpr std::string_view lfoShapes[] { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Sample and hold", "Smooth random", "Steps", "Points" };
constexpr std::string_view lfoModes[] { "Trigger", "Free", "One shot", "Envelope" };
constexpr std::string_view lfoSyncs[] { "Hertz", "Tempo" };

/** Fills the table in enum order and owns the text that is put together here. */
struct Builder
{
    ParameterTable& result;
    std::deque<std::string>& strings;
    std::string idPrefix {}, namePrefix {};
    std::size_t next = 0;
    std::vector<std::string_view> sourceNames {}, destinationNames {};

    std::string_view keep (std::string text)        { return strings.emplace_back (std::move (text)); }

    void add (ParameterInfo info, bool isStepped)
    {
        info.id = keep (idPrefix + std::string (info.id));
        info.name = keep (namePrefix + std::string (info.name));
        result.info[next] = info;
        result.isStepped[next++] = isStepped;
    }

    void number (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
    {
        add ({ id, name, min, max, value, unit, Scale::linear, {}, text }, false);
    }

    void logarithmic (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
    {
        add ({ id, name, min, max, value, unit, Scale::logarithmic, {}, text }, false);
    }

    void whole (std::string_view id, std::string_view name, float min, float max, float value, Unit unit, std::string_view text)
    {
        add ({ id, name, min, max, value, unit, Scale::linear, {}, text }, true);
    }

    void choice (std::string_view id, std::string_view name, Choices choices, int value, std::string_view text)
    {
        add ({ id, name, 0, (float) (choices.size() - 1), (float) value, Unit::none, Scale::linear, choices, text }, true);
    }

    void globals();
    void oscillator();
    void filter();
    void envelope (int index);
    void lfo();
    void modSlot();
    void modulationLists();
};

void Builder::globals()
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
    choice ("sub.wave", "Sub wave", subWaves, 0, "Waveform of the sub oscillator.");
    whole ("sub.octave", "Sub octave", -2, 1, -1, Unit::none, "Octave of the sub oscillator relative to the note.");
    number ("sub.level", "Sub level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the sub oscillator. The lowest setting is silent.");
    choice ("sub.route", "Sub route", routes, 3, "Which filters the sub passes through.");
    choice ("noise.type", "Noise type", FactoryTables::noiseNames, 0, "Colour of the noise.");
    number ("noise.keyTracking", "Noise key tracking", 0, 100, 0, Unit::percent, "How far the noise follows the played pitch.");
    number ("noise.level", "Noise level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the noise. The lowest setting is silent.");
    choice ("noise.route", "Noise route", routes, 0, "Which filters the noise passes through.");
    choice ("filter.routing", "Filter routing", routings, 0, "Serial feeds filter 1 into filter 2. Parallel runs them side by side.");

    for (int i = 1; i <= numMacros; ++i)
        number (keep ("macro" + std::to_string (i)), keep ("Macro " + std::to_string (i)), 0, 100, 0, Unit::percent,
                "A knob for the modulation matrix, to move several settings at once.");
}

void Builder::oscillator()
{
    const bool isFirst = idPrefix == "osc1.";
    choice ("on", "on", common::offOn, isFirst ? 1 : 0, "Turns the oscillator on.");
    choice ("table", "table", FactoryTables::names, 0, "The set of waveforms the oscillator plays.");
    number ("position", "position", 0, 100, 0, Unit::percent, "Which waveform of the table is heard. Moving it morphs the tone.");
    whole ("octave", "octave", -4, 4, 0, Unit::none, "Shifts the oscillator by octaves.");
    whole ("semitones", "semitones", -12, 12, 0, Unit::semitones, "Shifts the oscillator by semitones.");
    number ("fine", "fine tune", -100, 100, 0, Unit::cents, "Shifts the oscillator by less than a semitone.");
    whole ("unison", "unison", 1, maxUnison, 1, Unit::none, "How many copies play together. More sounds thicker, at the same loudness.");
    number ("detune", "detune", 0, 100, 15, Unit::cents, "How far apart in pitch the outermost copies are from the centre.");
    number ("detuneCurve", "detune curve", 1, 2, 1, Unit::none, "Higher values gather the copies near the centre pitch.");
    number ("blend", "blend", 0, 100, 75, Unit::percent, "Balance between the centre copies and the detuned ones. All are equal at 75.");
    number ("spread", "spread", 0, 100, 80, Unit::percent, "How widely the copies are placed in stereo.");
    number ("positionSpread", "position spread", 0, 100, 0, Unit::percent, "Gives each copy a different place in the table.");
    number ("warpSpread", "warp spread", 0, 100, 0, Unit::percent, "Gives each copy a different amount of warp.");
    choice ("warpMode", "warp mode", warps, 0, "How warp reshapes the waveform.");
    number ("warp", "warp", 0, 100, 0, Unit::percent, "How strongly the waveform is reshaped.");
    choice ("modMode", "modulation mode", modModes, 0, "Lets another source modulate this oscillator's phase, frequency or amplitude.");
    choice ("modSource", "modulation source", modInputs, 0, "What modulates this oscillator. The source is heard here even when its level is down.");
    number ("modAmount", "modulation amount", 0, 100, 0, Unit::percent, "Depth of the modulation from the other source.");
    number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the waveform a note starts.");
    number ("randomPhase", "random phase", 0, 100, 100, Unit::percent, "How much the starting point varies from note to note.");
    number ("level", "level", silentDb, 6, -6, Unit::decibels, "Loudness of the oscillator. The lowest setting is silent.");
    number ("pan", "pan", -100, 100, 0, Unit::percent, "Position between left and right.");
    choice ("route", "route", routes, 0, "Which filters the oscillator passes through.");
}

void Builder::filter()
{
    choice ("on", "on", common::offOn, 0, "Turns the filter on.");
    choice ("type", "type", filterTypeNames, 1, "What the filter removes and its character.");
    logarithmic ("cutoff", "cutoff", 10, 22000, 20000, Unit::hertz, "The frequency the filter works at.");
    number ("resonance", "resonance", 0, 100, 0, Unit::percent, "Emphasis at the cutoff. The ladder types whistle on their own near the top.");
    number ("drive", "drive", 0, 36, 0, Unit::decibels, "Pushes the filter into warm saturation.");
    number ("morph", "morph", 0, 100, 0, Unit::percent, "Sweeps Morph from low to high pass, Formant through the vowels, and dulls the comb types.");
    number ("keyTracking", "key tracking", 0, 200, 0, Unit::percent, "How far the cutoff follows the played pitch. At 100 it stays in tune.");
    number ("mix", "mix", 0, 100, 100, Unit::percent, "Balance between the unfiltered and filtered sound.");
}

void Builder::envelope (int index)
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

void Builder::lfo()
{
    choice ("shape", "shape", lfoShapes, 0, "The movement. Steps and Points draw it from the step values.");
    choice ("mode", "mode", lfoModes, 0, "Trigger restarts with each note, Free runs on, One shot and Envelope play once.");
    choice ("sync", "sync", lfoSyncs, 0, "Whether the speed is set in hertz or in note lengths.");
    logarithmic ("rate", "rate", 0.01f, 100, 1, Unit::hertz, "Speed when not synced to the tempo.");
    choice ("length", "length", LfoLength::names, noteLengthIndex ("1/4"), "Length of one cycle when synced to the tempo.");
    number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the shape it starts.");
    logarithmic ("delay", "delay", 0.001f, 10, 0.001f, Unit::seconds, "Wait before the movement starts. The lowest setting is none.");
    logarithmic ("rise", "rise", 0.001f, 10, 0.001f, Unit::seconds, "Time for the movement to reach full depth. The lowest setting is none.");
    number ("smoothing", "smoothing", 0, 200, 0, Unit::milliseconds, "Rounds off corners and jumps.");
    whole ("steps", "step count", 1, numLfoSteps, 8, Unit::none, "How many step values one cycle uses.");

    for (int i = 1; i <= numLfoSteps; ++i)
        number (keep ("step" + std::to_string (i)), keep ("step " + std::to_string (i)), -100, 100, i % 2 == 1 ? 100.0f : -100.0f, Unit::percent,
                "One value of the Steps and Points shapes.");
}

void Builder::modSlot()
{
    choice ("source", "source", sourceNames, 0, "What moves the target.");
    choice ("target", "target", destinationNames, 0, "The setting being moved.");
    number ("amount", "amount", -100, 100, 0, Unit::percent, "How far the source moves it, as a share of its whole range.");
    number ("curve", "curve", -100, 100, 0, Unit::percent, "Bends the source: positive reacts early, negative late.");
    choice ("via", "via", sourceNames, 0, "A second source that scales the amount.");
}

void Builder::modulationLists()
{
    const auto numbered = [this] (std::string text, int i)      { return keep (std::move (text) + " " + std::to_string (i + 1)); };

    sourceNames.push_back ("None");
    for (int i = 0; i < numEnvelopes; ++i)      sourceNames.push_back (numbered ("Envelope", i));
    for (int i = 0; i < numLfos; ++i)           sourceNames.push_back (numbered ("LFO", i));
    for (int i = 0; i < numMacros; ++i)         sourceNames.push_back (numbered ("Macro", i));
    sourceNames.insert (sourceNames.end(), { "Velocity", "Note", "Random", "Pressure", "Timbre", "Mod wheel" });

    namespace p = parameter;
    auto& parameters = result.destinationParameter;
    std::size_t index = 0;

    const auto pitch = [&] (std::string_view name)
    {
        parameters[index++] = -1;
        destinationNames.push_back (name);
    };

    const auto setting = [&] (int parameterIndex)
    {
        parameters[index++] = parameterIndex;
        destinationNames.push_back (result.info[(std::size_t) parameterIndex].name);
    };

    pitch ("None");
    pitch ("Pitch");

    for (int i = 0; i < numOscillators; ++i)
        pitch (keep ("Osc " + std::to_string (i + 1) + " pitch"));

    for (int i = 0; i < numOscillators; ++i)
        for (auto d : { p::position, p::fine, p::detune, p::blend, p::spread, p::warp, p::modAmount, p::level, p::pan })
            setting (p::of (i, d));

    setting (p::subLevel);
    setting (p::noiseLevel);
    setting (p::outputLevel);

    for (int i = 0; i < numFilters; ++i)
        for (auto d : { p::cutoff, p::resonance, p::drive, p::morph, p::mix })
            setting (p::of (i, d));

    for (int i = 0; i < numEnvelopes; ++i)
        for (auto d : { p::attack, p::decay, p::sustain, p::release })
            setting (p::of (i, d));

    for (int i = 0; i < numLfos; ++i)
        setting (p::of (i, p::rate));
}

struct OwnedTable
{
    ParameterTable table;
    std::deque<std::string> strings;
    std::vector<std::string_view> sourceNames, destinationNames;

    OwnedTable()
    {
        Builder b { table, strings };

        const auto section = [&b] (std::string id, std::string name)
        {
            b.idPrefix = id + ".";
            b.namePrefix = name + " ";
        };

        b.globals();

        for (int i = 0; i < numOscillators; ++i)
        {
            section ("osc" + std::to_string (i + 1), "Osc " + std::to_string (i + 1));
            b.oscillator();
        }

        for (int i = 0; i < numFilters; ++i)
        {
            section ("filter" + std::to_string (i + 1), "Filter " + std::to_string (i + 1));
            b.filter();
        }

        for (int i = 0; i < numEnvelopes; ++i)
        {
            section ("env" + std::to_string (i + 1), "Envelope " + std::to_string (i + 1));
            b.envelope (i);
        }

        for (int i = 0; i < numLfos; ++i)
        {
            section ("lfo" + std::to_string (i + 1), "LFO " + std::to_string (i + 1));
            b.lfo();
        }

        b.modulationLists();

        for (int i = 0; i < numModSlots; ++i)
        {
            section ("mod" + std::to_string (i + 1), "Mod " + std::to_string (i + 1));
            b.modSlot();
        }

        // The table refers to these lists, and moving a vector keeps its elements in place.
        sourceNames = std::move (b.sourceNames);
        destinationNames = std::move (b.destinationNames);
    }
};
}

const ParameterTable& parameterTable()
{
    static const OwnedTable instance;
    return instance.table;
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
