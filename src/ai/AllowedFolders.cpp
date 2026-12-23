#include "AllowedFolders.h"
#include <filesystem>

namespace daw::ai
{
namespace
{
namespace fs = std::filesystem;

fs::path pathOf (const juce::File& file)
{
    const auto name = file.getFullPathName();
    return fs::path (reinterpret_cast<const char8_t*> (name.toRawUTF8())).lexically_normal();
}

bool isInside (const fs::path& file, const fs::path& folder)
{
    const auto relative = file.lexically_relative (folder);
    return ! relative.empty() && *relative.begin() != "..";
}

/** The path as written is checked first: following links in a network path would already
    connect to that computer. */
bool isAllowed (const juce::File& file, const juce::File& folder)
{
    if (! isInside (pathOf (file), pathOf (folder))) return false;

    std::error_code fileError, folderError;
    const auto realFile = fs::weakly_canonical (pathOf (file), fileError), realFolder = fs::weakly_canonical (pathOf (folder), folderError);
    return ! fileError && ! folderError && isInside (realFile, realFolder);
}
}

bool isInAny (const std::vector<juce::File>& folders, const juce::File& file)
{
    return std::any_of (folders.begin(), folders.end(), [&] (auto& folder) { return isAllowed (file, folder); });
}
}
