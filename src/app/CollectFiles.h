#pragma once

#include "commands/ProjectFiles.h"

/** Bringing the audio that a project uses from elsewhere into its own folder, and finding what
    was moved away. Copying is only done when asked for: a project may share its samples with
    others, and they can be large. */
namespace daw::app
{
using commands::Replacement;

/** The audio files that are used, exist and aren't in the folder. */
std::vector<juce::File> filesOutside (const Project&, const juce::File& folder);

/** Copies files into a folder. A file that is already there with the same content is used as it
    is, and one with only the same name gets another. Takes a while; for any thread. */
Result<std::vector<Replacement>> copyFiles (const std::vector<juce::File>&, const juce::File& destination);

/** Looks for files by name in a folder and those inside it. Where several have the name, the
    one whose folders are most like the old ones wins. Takes a while; for any thread. */
std::vector<Replacement> findFiles (const std::vector<juce::File>& missing, const juce::File& folder, const std::function<bool()>& shouldStop = {});
}
