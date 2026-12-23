#pragma once

#include "commands/Session.h"

namespace daw::library { class SoundLibrary; }

/** Reading a project as compact text, for scripts and agents. */
namespace daw::commands
{
struct ReadOptions
{
    std::optional<int> since;           // only what changed after this revision
    int maxCharacters = 8000;           // about 2000 tokens

    // The user's sounds, and which of them the reader may know about; all if there is no function.
    const library::SoundLibrary* sounds = nullptr;
    std::function<bool (const juce::File&)> mayUseFile;
};

/** Answers queries separated by semicolons:

        song                        settings, sections and every track
        t3   pat2   c4              one object with what it holds
        pat2.notes                  its notes; add (bars=3..5) for some of them
        t3.vol                      one property
        tracks(name~'hat')          objects that match
        library('dusty kick')       sounds in the user's folders
        history                     what was done lately and by whom; (50) for more, (h12) for one with its script */
Result<std::string> read (const Session&, const std::string& query, const ReadOptions& = {});

/** Explains a command, a property's object, or "notes". Searches when nothing has that name. */
std::string help (const std::string& topic);
}
