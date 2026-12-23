#pragma once

#include "base/Result.h"
#include <juce_events/juce_events.h>
#include <string>
#include <vector>

/** Named settings for the built-in devices. The ones that come with the application are part
    of the program; the user's are text files in a folder of their own. */
namespace daw::presets
{
inline constexpr const char* extension = ".preset";

struct Preset
{
    std::string name, device;                           // the device's type id
    std::string tags;                                   // words to search by, separated by spaces
    std::vector<std::pair<std::string, std::string>> settings;      // what differs from the device's defaults
    bool isFactory = false;

    /** One "name = value" on each line, as in a script. */
    std::string toString() const;
};

/** Reads the text form. The name comes from the file. */
Result<Preset> parse (std::string name, const juce::String& text);

/** Reads every preset in a folder and those inside it, leaving out files that aren't one. Any thread. */
std::vector<Preset> readFolder (const juce::File&);

/** Every preset, the user's first. Message thread, like everything below. */
std::vector<Preset> all();

/** Those that have every word in their name, device or tags. */
std::vector<Preset> search (std::string_view words);

/** Accepts any part of a name that fits only one preset of the device. */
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
