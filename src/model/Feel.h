#pragma once

#include "notation/Groove.h"
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/** Swing and grooves. They change when notes are played, never the notes.

    A pattern has the song's feel unless it has a swing or a groove of its own; a groove goes before a
    swing. Each track takes as much of that as it is told to, so that a kick can stay on the grid. */
namespace daw
{
/** How a track plays a pattern where bars have this length. */
notation::Groove feelOf (const te::Track&, const juce::ValueTree& pattern, notation::Ticks bar);

/** In percent. Nothing for a pattern that follows the song. */
std::optional<double> swingOf (const juce::ValueTree& songOrPattern);

/** How much of the feel a track takes, in percent. */
double shareOfSwing (const te::Track&);

notation::Ticks swingStepOf (const te::Edit&);
}
