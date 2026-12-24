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

void addOscillator (TableBuilder& b, bool isFirst)
{
    b.choice ("on", "on", common::offOn, isFirst ? 1 : 0, "Turns the oscillator on.");
    b.choice ("table", "table", FactoryTables::names, 0, "The set of waveforms the oscillator plays.");
    b.number ("position", "position", 0, 100, 0, Unit::percent, "Which waveform of the table is heard. Moving it morphs the tone.");
    b.whole ("octave", "octave", -4, 4, 0, Unit::none, "Shifts the oscillator by octaves.");
    b.whole ("semitones", "semitones", -12, 12, 0, Unit::semitones, "Shifts the oscillator by semitones.");
    b.number ("fine", "fine tune", -100, 100, 0, Unit::cents, "Shifts the oscillator by less than a semitone.");
    b.whole ("unison", "unison", 1, maxUnison, 1, Unit::none, "How many copies play together. More sounds thicker, at the same loudness.");
    b.number ("detune", "detune", 0, 100, 15, Unit::cents, "How far apart in pitch the outermost copies are from the centre.");
    b.number ("detuneCurve", "detune curve", 1, 2, 1, Unit::none, "Higher values gather the copies near the centre pitch.");
    b.number ("blend", "blend", 0, 100, 75, Unit::percent, "Balance between the centre copies and the detuned ones. All are equal at 75.");
    b.number ("spread", "spread", 0, 100, 80, Unit::percent, "How widely the copies are placed in stereo.");
    b.number ("positionSpread", "position spread", 0, 100, 0, Unit::percent, "Gives each copy a different place in the table.");
    b.number ("warpSpread", "warp spread", 0, 100, 0, Unit::percent, "Gives each copy a different amount of warp.");
    b.choice ("warpMode", "warp mode", warps, 0, "How warp reshapes the waveform.");
    b.number ("warp", "warp", 0, 100, 0, Unit::percent, "How strongly the waveform is reshaped.");
    b.choice ("modMode", "modulation mode", modModes, 0, "Lets another source modulate this oscillator's phase, frequency or amplitude.");
    b.choice ("modSource", "modulation source", modInputs, 0, "What modulates this oscillator. The source is heard here even when its level is down.");
    b.number ("modAmount", "modulation amount", 0, 100, 0, Unit::percent, "Depth of the modulation from the other source.");
    b.number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the waveform a note starts.");
    b.number ("randomPhase", "random phase", 0, 100, 100, Unit::percent, "How much the starting point varies from note to note.");
    b.number ("level", "level", silentDb, 6, -6, Unit::decibels, "Loudness of the oscillator. The lowest setting is silent.");
    b.number ("pan", "pan", -100, 100, 0, Unit::percent, "Position between left and right.");
    b.choice ("route", "route", polysynth::routeNames, 0, "Which filters the oscillator passes through.");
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
        b.pitchDestination ("Osc " + std::to_string (i + 1) + " pitch");

    for (int i = 0; i < numOscillators; ++i)
        for (auto d : { p::position, p::fine, p::detune, p::blend, p::spread, p::warp, p::modAmount, p::level, p::pan })
            b.destination (p::of (i, d));

    b.destination (p::subLevel);
    b.destination (p::noiseLevel);
    return b.finish();
}
}

const ParameterTable& parameterTable()
{
    static const auto table = build();
    return table;
}
}
