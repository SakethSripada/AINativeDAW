#pragma once

#include "base/Result.h"
#include <juce_core/juce_core.h>
#include <optional>
#include <vector>

/** Earlier versions of a project, kept in a folder called Backups beside it. Each has the date
    and time at which it was saved in its name. Any thread. */
namespace daw::backups
{
/** Copies what the file holds now, before a save replaces it, and deletes backups that are no
    longer worth keeping. Does nothing if there is no such file yet. */
Status keep (const juce::File& project);

/** All backups of a project, newest first. */
std::vector<juce::File> of (const juce::File& project);

bool isBackup (const juce::File&);

/** When the version was saved. Nothing if the file isn't a backup. */
std::optional<juce::Time> timeOf (const juce::File& backup);

/** The project that a backup belongs to, whether or not it still exists. */
juce::File projectOf (const juce::File& backup);

/** Which of these times, newest first, to keep: the latest five, so that a bad save can be
    taken back, and the last of each of five more days, so that a busy hour doesn't push out
    last week. */
std::vector<bool> worthKeeping (const std::vector<juce::Time>&);
}
