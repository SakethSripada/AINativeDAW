#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace daw::ai
{
/** Whether a file, which needn't exist, is in one of the folders that the user lets agents use.
    Links that lead out of a folder don't count as in it. */
bool isInAny (const std::vector<juce::File>& folders, const juce::File&);
}
