#pragma once

#include "base/Result.h"
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

/** Recorded instruments come in packs. A pack is a folder with a pack.json that lists its sounds and
    says who made the recordings and under which licence, and it can be added or removed at any time. */
namespace daw::sampled
{
struct Sound
{
    std::string id;                                     // "pack/name", as devices store it
    std::string name, category, words;
    std::filesystem::path file, folder;                 // the SFZ file, and the pack it belongs to
};

/** What the people who made the recordings are owed. */
struct Credit
{
    std::string work, author, licence, source;
    std::filesystem::path licenceFile;                  // its full text, kept with the pack
};

struct Pack
{
    std::string id, name, version;
    std::filesystem::path folder;
    std::vector<Sound> sounds;
    std::vector<Credit> credits;
};

/** Where packs are kept: the folder that was chosen, or else the one that DAW_SOUNDS names. */
void setPackFolder (const std::filesystem::path&);
std::filesystem::path packFolder();

/** Fails with what is wrong with the pack. */
Result<Pack> readPack (const std::filesystem::path& folder);

/** Every pack that can be read, by name. Any thread. */
std::vector<Pack> installedPacks();

/** Takes an id, or a name that only one sound has. A sound that isn't there gives a text that says so. */
Result<Sound> findSound (std::string_view name);

/** Those that have all the words in their name, category or description. */
std::vector<Sound> searchSounds (std::string_view words);

/** One on each line, or why there is none. */
std::string listSounds (std::string_view words);

/** The credits of every installed pack, ready to be shown. */
std::string creditsText();
}
