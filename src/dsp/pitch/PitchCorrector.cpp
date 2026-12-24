#include "PitchCorrector.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** A pitch has to pass the middle between two notes by this much before the note changes. */
constexpr double beyondMiddle = 0.15;

/** Humanise takes over between these ages of a note, in seconds. */
constexpr double humaniseFrom = 0.2, humaniseTo = 0.5;

double ramp (double x)
{
    x = std::clamp (x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}
}

void PitchCorrector::rest()
{
    chosen.reset();
    correction = age = vibratoTurns = 0;
}

double PitchCorrector::choose (double pitch, const Settings& s, const HeldNotes& held) const
{
    double nearest = pitch, distance = 1000;
    const auto consider = [&] (double note)
    {
        const double away = std::abs (note - pitch) + (chosen && std::abs (*chosen - note) < 0.01 ? 0.0 : 2.0 * beyondMiddle);
        if (away < distance) { distance = away; nearest = note; }
    };

    if (! held.isEmpty() && s.played == Played::exact)
        return held.latest().pitch + held.latest().bendSemitones;

    if (! held.isEmpty() && s.played == Played::anyOctave)
    {
        held.forEach ([&] (const NoteEvent& e)
        {
            const double note = e.pitch + e.bendSemitones, octave = 12.0 * std::round ((pitch - note) / 12.0);
            for (double other : { -12.0, 0.0, 12.0 }) consider (note + octave + other);
        });
        return nearest;
    }

    const int middle = (int) std::lround (pitch);
    for (int note = middle - 11; note <= middle + 11; ++note)
        if ((s.notes >> (((note % 12) + 12) % 12) & 1) != 0)
            consider (note);

    return nearest;
}

double PitchCorrector::follow (double sung, double seconds, const Settings& s, const HeldNotes& held)
{
    const double pitch = sung - s.reference;
    const double note = choose (pitch, s, held);

    if (! chosen || std::abs (*chosen - note) > 0.5)
    {
        age = vibratoTurns = 0;
    }

    chosen = note;
    const double error = note - pitch;
    const double wanted = s.amount * error * (s.flexCents > 0 ? ramp ((std::abs (error) * 100.0 - s.flexCents) / 10.0) : 1.0);
    const double slower = 1.0 + 9.0 * s.humanise * ramp ((age - humaniseFrom) / (humaniseTo - humaniseFrom));
    correction += (wanted - correction) * onePoleCoefficient (s.retuneSeconds * slower, 1.0 / seconds);

    age += seconds;
    double vibrato = 0;

    if (s.vibratoCents > 0 && age > s.vibratoDelay)
    {
        vibrato = 0.01 * s.vibratoCents * ramp ((age - s.vibratoDelay) / 0.3) * std::sin (twoPi * vibratoTurns);
        vibratoTurns += s.vibratoHz * seconds;
        vibratoTurns -= std::floor (vibratoTurns);
    }

    return correction + vibrato;
}
}
