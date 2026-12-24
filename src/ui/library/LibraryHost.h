#pragma once

#include "library/KeptSounds.h"
#include "library/SoundLibrary.h"
#include "ui/library/MadePhrases.h"
#include "ui/library/Previews.h"
#include <set>

namespace daw::ui
{
inline constexpr int libraryWidth = 280;

/** What the library and the picker look like when they are opened again, also in another project. */
struct LibraryState
{
    bool isOpen = true;
    int width = libraryWidth;
    std::set<juce::String> openBranches { "drums" };
    Previews::Settings preview;
    std::string lastPlace;                      // the kind that was picked from last
    bool addsPhrase = false;                    // an example comes along as the first clip
};

/** What the application gives them. All of it must outlive the window. */
struct LibraryHost
{
    library::SoundLibrary& sounds;
    library::KeptSounds& kept;
    SoundPlayer& player;
    MadePhrases& phrases;
    LibraryState& state;
    std::function<void (std::function<void (juce::File)>)> chooseFolder {};
    std::function<void()> locateMissing {};

    /** Adds a folder of the user's, and looks into it. False if it was there. */
    bool addFolder (const juce::File& folder) const
    {
        auto folders = sounds.folders();
        if (std::ranges::any_of (folders, [&] (auto& f) { return f.file == folder; })) return false;
        folders.push_back ({ folder });
        sounds.setFolders (std::move (folders));
        return true;
    }
};
}
