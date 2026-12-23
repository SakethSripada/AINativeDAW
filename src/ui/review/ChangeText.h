#pragma once

#include "commands/Transaction.h"
#include "ui/support/Scene.h"

namespace daw::ui
{
/** Changes in the words that a musician would use, from what commands reported. */
class ChangeText
{
public:
    ChangeText (const Project& before, const Project& after, const Scene& sceneBefore, const Scene& sceneAfter)
        : old (before), project (after), now (sceneBefore), next (sceneAfter) {}

    /** The track that a change belongs to; 0 for the song and the master. */
    int trackOf (const commands::Change&) const;

    /** "2 steps added, 1 removed", "Volume -6 dB to -3 dB": one phrase for each kind of change. */
    juce::StringArray describe (const std::vector<commands::Change>&) const;

private:
    const Project& old;
    const Project& project;
    const Scene& now;
    const Scene& next;

    std::optional<Ticks> startOf (const commands::Change&) const;
    juce::String describeValue (const commands::Change&) const;
};
}
