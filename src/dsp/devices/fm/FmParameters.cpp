#include "dsp/devices/fm/FmParameters.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/devices/fm/FmWaves.h"

namespace daw::dsp::fm
{
namespace
{
constexpr std::string_view tunings[] { "Ratio", "Fixed" };

void addTone (TableBuilder& b, int i)
{
    b.choice ("on", "on", common::offOn, i == 0 ? 1 : 0, "Turns the operator on.");
    b.choice ("wave", "wave", waveNames, 0, "Its waveform. Noise gets brighter with the pitch and can't be modulated.");
    b.choice ("tuning", "tuning", tunings, 0, "Ratio follows the keys. Fixed stays at one frequency, for hammers, clicks and slow movement.");
    b.logarithmic ("ratio", "ratio", 0.0625f, 64, 1, Unit::none, "Its frequency as a multiple of the note's. Whole numbers are in tune, others sound like bells.");
    b.logarithmic ("hertz", "fixed frequency", 0.05f, 16000, 440, Unit::hertz, "Its frequency when the tuning is Fixed.");
    b.number ("detune", "detune", -100, 100, 0, Unit::cents, "Shifts it by less than a semitone.");
    b.number ("offset", "offset", -50, 50, 0, Unit::hertz, "Shifts it by the same number of hertz on every key, for beating that keeps its speed.");
    b.number ("level", "level", silentDb, 6, 0, Unit::decibels, "How strong it is, both where it modulates and where it is heard.");
    b.number ("output", "output", 0, 100, i == 0 ? 100 : 0, Unit::percent, "How much of it is heard directly. At 0 it only modulates others.");
    b.number ("pan", "pan", -100, 100, 0, Unit::percent, "Position between left and right of what is heard directly.");
    b.choice ("route", "route", polysynth::routeNames, 0, "Which filters it goes through.");
}

void addScaling (TableBuilder& b)
{
    b.number ("velocity", "velocity", -48, 48, 0, Unit::decibels, "How much weaker the softest touch makes it. Below 0 a hard touch does.");
    b.number ("keyCenter", "key center", 0, 127, 60, Unit::semitones, "The key at which its level is as set. 60 is middle C.");
    b.number ("keyBelow", "level below", -24, 24, 0, Unit::decibels, "Change of its level for each octave below the key center.");
    b.number ("keyAbove", "level above", -24, 24, 0, Unit::decibels, "Change of its level for each octave above the key center.");
    b.number ("keyTimes", "key times", 0, 100, 0, Unit::percent, "How much faster its envelope runs on high keys. At 100 twice as fast for each octave.");
    b.number ("phase", "phase", 0, 360, 0, Unit::degrees, "Where in the waveform a note starts.");
    b.number ("randomPhase", "random phase", 0, 100, 0, Unit::percent, "How much that varies from note to note.");
}

void addEnvelope (TableBuilder& b)
{
    const float shortest = 0.0001f;
    b.number ("start", "start level", silentDb, 0, silentDb, Unit::decibels, "Level from which the attack rises. The lowest setting is silent.");
    b.logarithmic ("delay", "delay", shortest, 10, shortest, Unit::seconds, "Wait before the attack. The lowest setting is none.");
    b.logarithmic ("attack", "attack", shortest, 30, 0.001f, Unit::seconds, "Time to rise to full level.");
    b.logarithmic ("hold", "hold", shortest, 10, shortest, Unit::seconds, "Time spent at full level. The lowest setting is none.");
    b.logarithmic ("decay", "decay", 0.001f, 30, 0.3f, Unit::seconds, "Time to fall to the break level.");
    b.number ("break", "break level", silentDb, 0, 0, Unit::decibels, "Level between decay and slope. The lowest setting is silent.");
    b.logarithmic ("slope", "slope", 0.001f, 30, 1, Unit::seconds, "Time to get from the break level to the sustain level, up or down.");
    b.number ("sustain", "sustain", silentDb, 0, 0, Unit::decibels, "Level while the note is held. The lowest setting is silent.");
    b.logarithmic ("release", "release", 0.001f, 30, 0.1f, Unit::seconds, "Time to fall to silence after the note ends.");
    b.number ("attackCurve", "attack curve", -100, 100, 0, Unit::percent, "Shape of the attack: negative starts slowly, positive starts fast.");
    b.number ("decayCurve", "decay curve", -100, 100, 40, Unit::percent, "Shape of everything after it: -100 is a straight line, higher moves faster at first.");
    b.choice ("loop", "loop", common::offOn, 0, "Attacks again when the sustain level is reached, for as long as the note is held.");
}

ParameterTable build()
{
    namespace p = parameter;
    TableBuilder b;

    // The operators have envelopes of their own, so the one over everything stays out of the way until it is wanted.
    b.changeDefault (p::of (0, polysynth::parameter::release), 30);

    for (int i = 0; i < numOperators; ++i)
    {
        const auto number = std::to_string (i + 1);
        b.section ("op" + number, "Operator " + number);
        addTone (b, i);
        addScaling (b);
        addEnvelope (b);

        for (int by = 0; by < numOperators; ++by)
        {
            if (by == i) b.number ("feedback", "feedback", 0, 100, 0, Unit::percent, "How much it modulates itself: more overtones like a saw, then noise.");
            else         b.number ("from" + std::to_string (by + 1), "from " + std::to_string (by + 1), 0, 100, 0, Unit::percent, "How much the operator with this number modulates it.");
        }
    }

    b.section ({}, {});
    b.number ("brightness", "Brightness", 0, 200, 100, Unit::percent, "Scales every modulation at once. 0 leaves the plain waveforms.");
    b.number ("times", "Envelope times", 10, 400, 100, Unit::percent, "Scales the times of all operator envelopes after the attack.");
    b.whole ("unison", "Unison", 1, maxCopies, 1, Unit::none, "How many copies of all operators play together. More is thicker, not louder.");
    b.number ("unisonDetune", "Unison detune", 0, 100, 12, Unit::cents, "How far the outermost copies are out of tune.");
    b.number ("unisonBlend", "Unison blend", 0, 100, 75, Unit::percent, "Balance of center and detuned copies, equal at 75.");
    b.number ("unisonSpread", "Unison spread", 0, 100, 80, Unit::percent, "How wide the copies are in stereo.");

    for (int i = 1; i <= numOperators; ++i)
        b.pitchDestination ("op" + std::to_string (i) + ".pitch", "Operator " + std::to_string (i) + " pitch");

    for (int i = 0; i < numOperators; ++i)
    {
        for (auto d : { p::ratio, p::detune, p::offset, p::level, p::output, p::pan, p::attack, p::decay, p::sustain, p::release })
            b.destination (p::of (i, d));

        for (int by = 0; by < numOperators; ++by)
            b.destination (p::modulation (i, by));
    }

    for (int d : { (int) p::brightness, (int) p::times, (int) p::unisonDetune, (int) p::unisonBlend, (int) p::unisonSpread })
        b.destination (d);

    return b.finish();
}
}

const ParameterTable& parameterTable()
{
    static const auto table = build();
    return table;
}
}
