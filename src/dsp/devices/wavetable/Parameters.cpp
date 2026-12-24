#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/synth/FactoryTables.h"

namespace daw::dsp::wavetable
{
namespace
{
constexpr std::string_view subWaves[] { "Sine", "Triangle", "Saw", "Square" };
constexpr std::string_view warps[] { "Off", "Sync", "Bend +", "Bend -", "Asymmetry", "Pulse width", "Mirror", "Quantise", "Fold" };
constexpr std::string_view modModes[] { "Off", "Phase", "Frequency", "Amplitude", "Ring" };
constexpr std::string_view modInputs[] { "Other oscillator", "Sub", "Noise" };

constexpr std::string_view fileText = "Audio to use as the table: cycles of 2048 samples, or a held note, which is cut into cycles.";
constexpr std::string_view formulaText = "Your own table: partials: gives the level of harmonic h, wave: the waveform at phase p, 0 to 1. x is the position, 0 to 1.";

void addOscillator (TableBuilder& b, bool isFirst)
{
    b.choice ("on", "on", common::offOn, isFirst ? 1 : 0, "Turns it on.");
    b.choice ("table", "table", FactoryTables::names, 0, "The set of waveforms it plays.");
    b.number ("position", "position", 0, 100, 0, Unit::percent, "Which waveform of the table is heard, from first to last.");
    b.whole ("octave", "octave", -4, 4, 0, Unit::none, "Shifts it by octaves.");
    b.whole ("semitones", "semitones", -12, 12, 0, Unit::semitones, "Shifts it by semitones.");
    b.number ("fine", "fine tune", -100, 100, 0, Unit::cents, "Shifts it by less than a semitone.");
    b.whole ("unison", "unison", 1, maxUnison, 1, Unit::none, "How many copies play together. More is thicker, not louder.");
    b.number ("detune", "detune", 0, 100, 15, Unit::cents, "How far the outermost copies are out of tune.");
    b.number ("detuneCurve", "detune curve", 1, 2, 1, Unit::none, "Higher gathers the copies near the centre pitch.");
    b.number ("blend", "blend", 0, 100, 75, Unit::percent, "Balance of centre and detuned copies, equal at 75.");
    b.number ("spread", "spread", 0, 100, 80, Unit::percent, "How wide the copies are in stereo.");
    b.number ("positionSpread", "position spread", 0, 100, 0, Unit::percent, "Gives each copy another place in the table.");
    b.number ("warpSpread", "warp spread", 0, 100, 0, Unit::percent, "Gives each copy a different amount of warp.");
    b.choice ("warpMode", "warp mode", warps, 0, "How warp reshapes the waveform.");
    b.number ("warp", "warp", 0, 100, 0, Unit::percent, "How strongly the waveform is reshaped.");
    b.choice ("modMode", "modulation mode", modModes, 0, "How another source modulates this oscillator.");
    b.choice ("modSource", "modulation source", modInputs, 0, "The other source, heard here even when its level is down.");
    b.number ("modAmount", "modulation amount", 0, 100, 0, Unit::percent, "Depth of that modulation.");
    b.number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the waveform a note starts.");
    b.number ("randomPhase", "random phase", 0, 100, 100, Unit::percent, "How much that varies from note to note.");
    b.number ("level", "level", silentDb, 6, -6, Unit::decibels, "Loudness. The lowest setting is silent.");
    b.number ("pan", "pan", -100, 100, 0, Unit::percent, "Position between left and right.");
    b.choice ("route", "route", polysynth::routeNames, 0, "Which filters it goes through.");
}

void addSubAndNoise (TableBuilder& b)
{
    b.choice ("sub.wave", "Sub wave", subWaves, 0, "Waveform of the sub oscillator.");
    b.whole ("sub.octave", "Sub octave", -2, 1, -1, Unit::none, "Octave of the sub oscillator relative to the note.");
    b.number ("sub.level", "Sub level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the sub oscillator. The lowest setting is silent.");
    b.choice ("sub.route", "Sub route", polysynth::routeNames, 3, "Which filters the sub passes through.");
    b.choice ("noise.type", "Noise type", FactoryTables::noiseNames, 0, "Colour of the noise.");
    b.number ("noise.keyTracking", "Noise key tracking", 0, 100, 0, Unit::percent, "How far the noise follows the played pitch.");
    b.number ("noise.level", "Noise level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the noise. The lowest setting is silent.");
    b.choice ("noise.route", "Noise route", polysynth::routeNames, 0, "Which filters the noise passes through.");
}

ParameterTable build()
{
    namespace p = parameter;
    TableBuilder b;

    for (int i = 0; i < numOscillators; ++i)
    {
        b.section ("osc" + std::to_string (i + 1), "Osc " + std::to_string (i + 1));
        addOscillator (b, i == 0);
    }

    b.section ({}, {});
    addSubAndNoise (b);

    for (int i = 0; i < numOscillators; ++i)
        b.pitchDestination ("osc" + std::to_string (i + 1) + ".pitch", "Osc " + std::to_string (i + 1) + " pitch");

    for (int i = 0; i < numOscillators; ++i)
        for (auto d : { p::position, p::fine, p::detune, p::blend, p::spread, p::warp, p::modAmount, p::level, p::pan })
            b.destination (p::of (i, d));

    b.destination (p::subLevel);
    b.destination (p::noiseLevel);

    using Kind = DataInfo::Kind;
    b.text ({ "osc1.file", "Osc 1 file", Kind::file, fileText, {} });
    b.text ({ "osc1.formula", "Osc 1 formula", Kind::text, formulaText, "wave: tanh((1+9*x)*sine(p))" });
    b.text ({ "osc2.file", "Osc 2 file", Kind::file, fileText, {} });
    b.text ({ "osc2.formula", "Osc 2 formula", Kind::text, formulaText, "partials: odd(h)/h^(1+x)" });
    return b.finish();
}
}

const ParameterTable& parameterTable()
{
    static const auto table = build();
    return table;
}
}
