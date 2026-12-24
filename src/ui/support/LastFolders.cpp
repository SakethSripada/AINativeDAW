#include "LastFolders.h"

namespace daw::ui
{
namespace
{
constexpr const char* names[] { "songs", "exports", "samples" };        // in the order of the kinds
}

juce::File LastFolders::of (Kind kind, const juce::File& other) const
{
    using F = juce::File;
    const auto usual = F::getSpecialLocation (kind == Kind::songs ? F::userDocumentsDirectory : F::userMusicDirectory);
    for (auto& folder : { folders[(std::size_t) kind], other, usual }) if (folder.isDirectory()) return folder;
    return F::getSpecialLocation (F::userHomeDirectory);        // not every Linux home has the others
}

void LastFolders::set (Kind kind, const juce::File& folder)
{
    if (std::exchange (folders[(std::size_t) kind], folder) != folder && onChanged) onChanged (toText());
}

juce::String LastFolders::toText() const
{
    juce::StringArray lines;
    for (std::size_t i = 0; i < folders.size(); ++i) if (folders[i] != juce::File()) lines.add (names[i] + juce::String (" ") + folders[i].getFullPathName());
    return lines.joinIntoString ("\n");
}

void LastFolders::fromText (const juce::String& text)
{
    folders = {};
    for (auto& line : juce::StringArray::fromLines (text))
        for (std::size_t i = 0; i < folders.size(); ++i)
            if (const auto path = line.fromFirstOccurrenceOf (" ", false, false); line.upToFirstOccurrenceOf (" ", false, false) == names[i] && juce::File::isAbsolutePath (path))
                folders[i] = juce::File (path);
}
}
