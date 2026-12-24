#pragma once

#include <tracktion_engine/tracktion_engine.h>

/** Soloing a return, such as a shared reverb, lets one hear what the tracks send to it, and not the tracks themselves.
    So they go on working behind the solo, for those sends alone. */
namespace daw::solo
{
namespace te = tracktion::engine;

/** Whether this send goes to a return that is soloed, from a track that isn't muted. */
bool feedsSoloedReturn (te::AuxSendPlugin&);
bool feedsSoloedReturn (te::Track&);

/** Whether changing solo or mute on this track's state changes what feeds a soloed return. The graph is made for that. */
bool concernsReturns (te::Edit&, const juce::ValueTree& track);
}
