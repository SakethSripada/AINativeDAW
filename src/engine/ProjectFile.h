#pragma once

#include "model/Project.h"

/** Projects on disk: the whole edit as XML. */
namespace daw
{
inline constexpr const char* projectFileExtension = ".daw";

/** Writes to a temporary file first, so a failure can't damage the saved project. */
Status saveProject (const Project&, const juce::File&);
Result<std::unique_ptr<Project>> loadProject (te::Engine&, const juce::File&);
}
