#pragma once

#include "library/SoundLibrary.h"
#include "base/Result.h"

/** Searching the user's sounds as text, for scripts and agents. */
namespace daw::commands
{
/** Answers what is between the brackets of library('dusty kick', tempo=80..100, key=Fm). Only
    sounds that may be used are mentioned; without mayUse that is all of them. */
Result<std::string> listSounds (const library::SoundLibrary&, const std::string& query, const std::function<bool (const juce::File&)>& mayUse);
}
