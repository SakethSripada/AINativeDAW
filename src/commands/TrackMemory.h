#pragma once

#include "commands/Transaction.h"

namespace daw::commands
{
/** How a track was at one moment, with its sound, name and effects, and for a group with every track in it.
    Later that moment can be compared with another, and what changed between the two set back. Whatever was
    changed before or after them stays, on this track as elsewhere. */
class TrackMemory
{
public:
    TrackMemory() = default;
    TrackMemory (const Project&, int track);

    bool isValid() const                                { return copy.isValid(); }

    /** In the project. The changes are recorded like those of any command. */
    void setBack (Transaction&, const TrackMemory& until) const;

    /** In a copy of the whole project's state that nothing else uses yet. */
    void setBack (juce::ValueTree song, const TrackMemory& until) const;

private:
    int number = 0;
    juce::ValueTree copy;
    std::vector<juce::ValueTree> parts;                 // the project's own nodes, so that one that was taken out can return as itself
};
}
