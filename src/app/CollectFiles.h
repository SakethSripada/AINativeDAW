#pragma once

#include "model/Project.h"

/** Bringing the audio that a project uses from elsewhere into its own folder. It is only done
    when asked for: a project may share its samples with others, and they can be large. */
namespace daw::app
{
/** The audio files that are used, exist and aren't in the folder. */
std::vector<juce::File> filesOutside (const Project&, const juce::File& folder);

struct CopiedFile { juce::File from, to; };

/** Copies files into a folder. A file that is already there with the same content is used as it
    is, and one with only the same name gets another. Takes a while; for any thread. */
Result<std::vector<CopiedFile>> copyFiles (const std::vector<juce::File>&, const juce::File& destination);

/** A script that makes the project use the copies, to be one undo step. */
std::string scriptToUse (const Project&, const std::vector<CopiedFile>&);
}
