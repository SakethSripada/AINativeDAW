#pragma once

#include <filesystem>
#include <juce_core/juce_core.h>

namespace daw::sampled
{
/** Packs know their files by standard paths, the rest of the program by JUCE's. */
inline juce::File toFile (const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return juce::File (juce::String::fromUTF8 (reinterpret_cast<const char*> (text.data()), (int) text.size()));
}
}
