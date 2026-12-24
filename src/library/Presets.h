#pragma once

#include "library/PresetText.h"
#include <juce_events/juce_events.h>

/** Named settings for the built-in devices, alone or in chains. The ones that come with the application are part
    of the program; the user's are text files in a folder of their own. */
namespace daw::presets
{
inline constexpr const char* extension = ".preset";

/** Reads every preset in a folder and those inside it, leaving out files that aren't one. Any thread. */
std::vector<Preset> readFolder (const juce::File&);

/** Every preset, the user's first. Message thread, like everything below. */
std::vector<Preset> all();

/** Another number whenever all() is no longer the same. */
int revision();

/** Those that every word fits, the best first. See fit() in PresetWords.h. */
std::vector<Preset> search (std::string_view words);

/** For when that finds nothing: those that as many of the words fit as possible. */
std::vector<Preset> closest (std::string_view words);

/** Accepts any part of a name that fits only one preset of the device. A chain belongs to its first device. */
Result<Preset> find (std::string_view name, std::string_view device);

/** Where the user's presets are kept. They are read in the background; onRead is called on the
    message thread once they can be found. */
void setUserFolder (const juce::File&, std::function<void()> onRead = {});
juce::File userFolder();

/** Fails if the name can't be a file's name or belongs to a factory preset, or if one of the
    user's has it and may not be replaced. */
Status checkCanSave (const Preset&, bool mayReplace);

/** Writes the file before it returns, so that the caller can say whether it worked. It is tiny,
    and only written when someone asks. */
Status save (const Preset&, bool mayReplace);
}
