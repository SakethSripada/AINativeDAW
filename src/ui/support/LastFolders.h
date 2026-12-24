#pragma once

#include <juce_core/juce_core.h>
#include <array>

namespace daw::ui
{
/** Where the user went last for each kind of file, for every project: the window that chooses the next one
    begins there. The application keeps the text between sessions. For the message thread only. */
class LastFolders
{
public:
    enum class Kind { songs, exports, samples };

    static LastFolders& get()                           { static LastFolders folders; return folders; }

    /** The last folder if it is still there, then the other one if that is given, and else where the system keeps such files. */
    juce::File of (Kind, const juce::File& other = {}) const;
    void set (Kind, const juce::File& folder);

    std::function<void (const juce::String&)> onChanged;

    juce::String toText() const;                        // "songs /home/ada/Songs", a line for each
    void fromText (const juce::String&);

private:
    std::array<juce::File, 3> folders;
};
}
