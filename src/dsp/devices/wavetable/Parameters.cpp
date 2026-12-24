#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/synth/FactorySounds.h"
#include "dsp/synth/FactoryTables.h"

namespace daw::dsp::wavetable
{
namespace
{
constexpr std::string_view subWaves[] { "Sine", "Triangle", "Saw", "Square" };
constexpr std::string_view warps[] { "Off", "Sync", "Bend +", "Bend -", "Asymmetry", "Pulse width", "Mirror", "Quantize", "Fold" };
constexpr std::string_view modModes[] { "Off", "Phase", "Frequency", "Amplitude", "Ring" };
constexpr std::string_view modInputs[] { "Other oscillator", "Sub", "Noise", "Oscillator 3" };
constexpr std::string_view thirdModInputs[] { "Oscillator 1", "Oscillator 2", "Sub", "Noise" };
constexpr std::string_view sampleModes[] { "Once", "Loop", "Back and forth" };

constexpr std::string_view fileText = "Audio to use as the table: cycles of 2048 samples, or a held note, which is cut into cycles.";
constexpr std::string_view formulaText = "Your own table: partials: gives the level of harmonic h, wave: the waveform at phase p, 0 to 1. x is the position, 0 to 1.";

constexpr std::string_view soundText = "Audio to play instead of the built-in sound. Its own pitch is set by the root.";

void addOscillator (TableBuilder& b, int index)
{
    b.choice ("on", "on", common::offOn, index == 0 ? 1 : 0, "Turns it on.");
    b.choice ("table", "table", FactoryTables::names, 0, "The set of waveforms it plays.");
    b.number ("position", "position", 0, 100, 0, Unit::percent, "Which waveform of the table is heard, from first to last.");
    b.whole ("octave", "octave", -4, 4, 0, Unit::none, "Shifts it by octaves.");
    b.whole ("semitones", "semitones", -12, 12, 0, Unit::semitones, "Shifts it by semitones.");
    b.number ("fine", "fine tune", -100, 100, 0, Unit::cents, "Shifts it by less than a semitone.");
    b.whole ("unison", "unison", 1, maxUnison, 1, Unit::none, "How many copies play together. More is thicker, not louder.");
    b.number ("detune", "detune", 0, 100, 15, Unit::cents, "How far the outermost copies are out of tune.");
    b.number ("detuneCurve", "detune curve", 1, 2, 1, Unit::none, "Higher gathers the copies near the center pitch.");
    b.number ("blend", "blend", 0, 100, 75, Unit::percent, "Balance of center and detuned copies, equal at 75.");
    b.number ("spread", "spread", 0, 100, 80, Unit::percent, "How wide the copies are in stereo.");
    b.number ("positionSpread", "position spread", 0, 100, 0, Unit::percent, "Gives each copy another place in the table.");
    b.number ("warpSpread", "warp spread", 0, 100, 0, Unit::percent, "Gives each copy a different amount of warp.");
    b.choice ("warpMode", "warp mode", warps, 0, "How warp reshapes the waveform.");
    b.number ("warp", "warp", 0, 100, 0, Unit::percent, "How strongly the waveform is reshaped.");
    b.choice ("modMode", "modulation mode", modModes, 0, "How another source modulates this oscillator.");
    b.choice ("modSource", "modulation source", index < numFirstOscillators ? std::span<const std::string_view> (modInputs) : thirdModInputs, 0, "What modulates it, even when its own level is down.");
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
    b.whole ("sub.octave", "Sub octave", -2, 1, 0, Unit::none, "Octave of the sub oscillator relative to the note.");
    b.number ("sub.level", "Sub level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the sub oscillator. The lowest setting is silent.");
    b.choice ("sub.route", "Sub route", polysynth::routeNames, 3, "Which filters the sub passes through.");
    b.choice ("noise.type", "Noise type", FactoryTables::noiseNames, 0, "Color of the noise.");
    b.number ("noise.keyTracking", "Noise key tracking", 0, 100, 0, Unit::percent, "How far the noise follows the played pitch.");
    b.number ("noise.level", "Noise level", silentDb, 6, silentDb, Unit::decibels, "Loudness of the noise. The lowest setting is silent.");
    b.choice ("noise.route", "Noise route", polysynth::routeNames, 0, "Which filters the noise passes through.");
}

/** What the sample and the grains have in common. */
void addTuning (TableBuilder& b)
{
    b.whole ("root", "root", 0, 127, FactorySounds::root, Unit::none, "The key that plays a sound of your own at its original pitch, 60 for middle C.");
    b.number ("keyTracking", "key tracking", 0, 100, 100, Unit::percent, "How far the pitch follows the keys. At 0 every key sounds alike.");
    b.whole ("octave", "octave", -4, 4, 0, Unit::none, "Shifts it by octaves.");
    b.whole ("semitones", "semitones", -12, 12, 0, Unit::semitones, "Shifts it by semitones.");
    b.number ("fine", "fine tune", -100, 100, 0, Unit::cents, "Shifts it by less than a semitone.");
    b.number ("level", "level", silentDb, 6, -6, Unit::decibels, "Loudness. The lowest setting is silent.");
    b.number ("pan", "pan", -100, 100, 0, Unit::percent, "Balance between left and right.");
    b.choice ("route", "route", polysynth::routeNames, 0, "Which filters it goes through.");
}

void addSample (TableBuilder& b)
{
    b.choice ("on", "on", common::offOn, 0, "Turns it on.");
    b.choice ("sound", "sound", FactorySounds::names, 0, "The built-in sound it plays, unless you give it one of your own.");
    b.choice ("mode", "mode", sampleModes, 0, "Whether it plays to its end, or goes around a part of it while the note sounds.");
    b.choice ("reverse", "reverse", common::offOn, 0, "Plays it backward.");
    b.number ("start", "start", 0, 100, 0, Unit::percent, "Where in the sound a note starts. Behind the loop it starts at the loop.");
    b.number ("loopStart", "loop start", 0, 100, 40, Unit::percent, "Where the part that repeats begins.");
    b.number ("loopEnd", "loop end", 0, 100, 90, Unit::percent, "Where the part that repeats ends.");
    b.number ("loopFade", "loop fade", 0, 50, 25, Unit::percent, "How much of a loop fades over into its next round. Back and forth has no need of it.");
    addTuning (b);
}

void addGrains (TableBuilder& b)
{
    b.choice ("on", "on", common::offOn, 0, "Turns it on.");
    b.choice ("sound", "sound", FactorySounds::names, 8, "The built-in sound the grains are cut from, unless you give it one of your own.");
    b.number ("position", "position", 0, 100, 30, Unit::percent, "Where in the sound the grains are cut out.");
    b.number ("scan", "scan", -200, 200, 0, Unit::percent, "How fast that place moves on. 0 stands still, 100 is the sound's own pace.");
    b.logarithmic ("size", "size", 5, 1000, 120, Unit::milliseconds, "Length of a grain.");
    b.logarithmic ("density", "density", 1, 200, 25, Unit::hertz, "Grains per second. Up to 32 sound at once.");
    b.number ("scatter", "scatter", 0, 1000, 40, Unit::milliseconds, "How far grains stray from their place and their beat.");
    b.number ("pitchSpread", "pitch spread", 0, 24, 0, Unit::semitones, "How far the pitch of each grain strays.");
    b.number ("reverse", "reverse", 0, 100, 0, Unit::percent, "How many of the grains play backward.");
    b.number ("width", "width", 0, 100, 60, Unit::percent, "How far to the sides grains appear.");
    b.number ("shape", "shape", 0, 100, 0, Unit::percent, "From soft, bell-shaped grains to hard-edged ones.");
    addTuning (b);
}

ParameterTable build()
{
    namespace p = parameter;
    TableBuilder b;

    const auto oscillator = [&] (int i)
    {
        b.section ("osc" + std::to_string (i + 1), "Osc " + std::to_string (i + 1));
        addOscillator (b, i);
        b.section ({}, {});
    };

    for (int i = 0; i < numFirstOscillators; ++i) oscillator (i);
    addSubAndNoise (b);
    oscillator (numFirstOscillators);
    b.section ("sample", "Sample");
    addSample (b);
    b.section ("grain", "Grains");
    addGrains (b);
    b.section ({}, {});

    for (int i = 0; i < numFirstOscillators; ++i)
        b.pitchDestination ("osc" + std::to_string (i + 1) + ".pitch", "Osc " + std::to_string (i + 1) + " pitch");

    const auto oscillatorTargets = [&] (int i)
    {
        for (auto d : { p::position, p::fine, p::detune, p::blend, p::spread, p::warp, p::modAmount, p::level, p::pan })
            b.destination (p::of (i, d));
    };

    for (int i = 0; i < numFirstOscillators; ++i) oscillatorTargets (i);

    b.destination (p::subLevel);
    b.destination (p::noiseLevel);

    b.pitchDestination ("osc3.pitch", "Osc 3 pitch");
    oscillatorTargets (numFirstOscillators);
    b.pitchDestination ("sample.pitch", "Sample pitch");
    for (int i : { (int) p::sampleStart, (int) p::sampleFine, (int) p::sampleLevel, (int) p::samplePan }) b.destination (i);
    b.pitchDestination ("grain.pitch", "Grains pitch");
    for (int i : { (int) p::grainPosition, (int) p::grainScan, (int) p::grainSize, (int) p::grainDensity, (int) p::grainScatter, (int) p::grainPitchSpread,
                   (int) p::grainFine, (int) p::grainLevel, (int) p::grainPan }) b.destination (i);

    using Kind = DataInfo::Kind;
    b.text ({ "osc1.file", "Osc 1 file", Kind::file, fileText, {} });
    b.text ({ "osc1.formula", "Osc 1 formula", Kind::text, formulaText, "wave: tanh((1+9*x)*sine(p))" });
    b.text ({ "osc2.file", "Osc 2 file", Kind::file, fileText, {} });
    b.text ({ "osc2.formula", "Osc 2 formula", Kind::text, formulaText, "partials: odd(h)/h^(1+x)" });
    b.text ({ "osc3.file", "Osc 3 file", Kind::file, fileText, {} });
    b.text ({ "osc3.formula", "Osc 3 formula", Kind::text, formulaText, "partials: 1/h^(1+x)" });
    b.text ({ "sample.file", "Sample file", Kind::file, soundText, {} });
    b.text ({ "grain.file", "Grains file", Kind::file, soundText, {} });
    return b.finish();
}
}

const ParameterTable& parameterTable()
{
    static const auto table = build();
    return table;
}
}
