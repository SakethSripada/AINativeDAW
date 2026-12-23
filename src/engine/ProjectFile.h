#pragma once

#include "model/Project.h"

/** Saving projects and opening them again. Message thread. */
namespace daw::projectfile
{
inline constexpr const char* extension = ".song";

/** Writes the whole file beside the old one, then swaps them, so a crash or a full disk
    leaves the old version. Files inside the project's folder are stored by relative path,
    so the folder can be moved. The undo history is not affected. */
Status save (const Project&, const juce::File&);

Result<std::unique_ptr<Project>> open (te::Engine&, const juce::File&);

/** Files that devices refer to but that can't be found. */
std::vector<juce::File> missingFiles (const Project&);
}
