#pragma once

#include <juce_core/juce_core.h>

namespace daw
{
/** Until December 2026 the application was called AINativeDAW, and so were its folders. */
inline constexpr const char* formerName = "AINativeDAW";

/** Gives a folder the application's name, and the files in it that are called after the old one, so that
    settings, presets and sounds are still there. Does nothing if there already is a folder of the new name. */
void takeOver (const juce::File& formerFolder, const juce::File& folder);
}
