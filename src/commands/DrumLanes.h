#pragma once

#include "model/Project.h"
#include "notation/Notes.h"

namespace daw::commands
{
/** What lines of notes can be headed with in a pattern: its tracks, or on a track that plays a drum kit the
    drums of the kit, so that "kick: 1 3" needs no key. */
std::vector<notation::Lane> lanesFor (const Project&, const juce::ValueTree& pattern);

/** The drums of a kit under the names that lines use. */
std::vector<notation::Lane> kitLanes (int track);
}
