#pragma once

#include "model/Project.h"

/** The tempo and the meter of a song, and how they change on the way.

    A beat is always a quarter note and lasts 60 / tempo seconds, in any meter. Whatever is in the
    song stays on its beats when either is changed. Only audio that doesn't follow the tempo keeps
    its length in seconds, from the beat it starts on.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::songtime
{
using notation::Ticks;

struct TempoChange
{
    Ticks at = 0;
    double bpm = 120;
    bool glides = false;                // evenly to the next change, rather than staying until then

    bool operator== (const TempoChange&) const = default;
};

/** By time; the first is at 0. */
std::vector<TempoChange> temposOf (const te::Edit&);
double tempoAt (const std::vector<TempoChange>&, Ticks);
double tempoAt (const te::Edit&, Ticks);
bool hasOneTempo (const te::Edit&);

/** Takes the place of all tempos there were. */
void setTempos (Project&, std::vector<TempoChange>);

notation::BarMap barsOf (const te::Edit&);

/** Takes the place of all meters there were. Content stays where it is; only the bar lines move. */
void setMeters (Project&, const notation::BarMap&);

te::TimePosition toTime (const te::Edit&, Ticks);
Ticks toTicks (const te::Edit&, te::TimePosition);

/** The times between two beats, for a clip there. */
te::TimeRange toTimeRange (const te::Edit&, Ticks start, Ticks length);

/** The engine keeps how far into its content a clip starts as a time at the tempo of its start,
    whatever the tempo does after that. */
te::TimeDuration offsetTime (const te::Edit&, te::TimePosition clipStart, double beats);
}
