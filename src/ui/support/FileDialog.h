#pragma once

#include "base/AudioFileTypes.h"
#include "ui/support/LastFolders.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** The system's window for choosing a file, or JUCE's own where there is none. One is open at a time, and it
    goes with its owner. It begins where the last file of the same kind was, unless it is told where. */
class FileDialog final : private juce::FocusChangeListener
{
public:
    using Kind = LastFolders::Kind;
    using Chosen = std::function<void (juce::File)>;        // nothing happens if the user cancels

    static constexpr const char* audioFiles = audiofiles::patterns;

    FileDialog() = default;
    ~FileDialog() override;

    void open (const juce::String& title, Kind, const juce::String& pattern, Chosen, const juce::File& start = {});
    void openSeveral (const juce::String& title, Kind, const juce::String& pattern, std::function<void (const juce::Array<juce::File>&)> chosen);
    void save (const juce::String& title, Kind, const juce::File& suggestion, const juce::String& pattern, Chosen);

    /** Without a start it begins in the user's own folder. */
    void chooseFolder (const juce::String& title, Chosen, const juce::File& start = {});

private:
    std::unique_ptr<juce::FileChooser> chooser;

    void launch (int flags, std::optional<Kind>, std::function<void (const juce::Array<juce::File>&)> chosen);
    void globalFocusChanged (juce::Component* focused) override;
};
}
