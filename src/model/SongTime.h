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

/** Makes sure that there is a change at this place, without changing how the song goes. A glide across
    it is over just before, so that what comes from there on can be replaced on its own. */
void cutAt (std::vector<TempoChange>&, Ticks);

/** Takes the place of all tempos there were. Not during a recording: what was played to one tempo has no place in another. */
Status setTempos (Project&, std::vector<TempoChange>);
Status checkCanSetTempos (const Project&);

notation::BarMap barsOf (const te::Edit&);

/** Takes the place of all meters there were. Content stays where it is; only the bar lines move. */
void setMeters (Project&, const notation::BarMap&);

te::TimePosition toTime (const te::Edit&, Ticks);
Ticks toTicks (const te::Edit&, te::TimePosition);

/** The times between two beats, for a clip there. */
te::TimeRange toTimeRange (const te::Edit&, Ticks start, Ticks length);

/** The engine keeps how far into its content a clip starts as a time, and counts the beats in it
    back from the start of the clip, through whatever the tempo did before. */
te::TimeDuration offsetTime (const te::Edit&, te::TimePosition clipStart, double beats);
}
