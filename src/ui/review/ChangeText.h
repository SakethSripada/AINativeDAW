#pragma once

#include "commands/Transaction.h"
#include "ui/support/Scene.h"

namespace daw::ui
{
/** Changes in the words that a musician would use, from what commands reported. */
class ChangeText
{
public:
    /** After is the project with the changes in it. */
    ChangeText (const Project& projectAfter, const Scene& before, const Scene& after) : project (projectAfter), now (before), next (after) {}

    /** The track that a change belongs to; 0 for the song and the master. */
    int trackOf (const commands::Change&) const;

    /** "2 steps added, 1 removed", "Volume -6 dB to -3 dB": one phrase for each kind of change. */
    juce::StringArray describe (const std::vector<commands::Change>&) const;

private:
    const Project& project;
    const Scene& now;
    const Scene& next;

    juce::String describeValue (const commands::Change&) const;
};
}
