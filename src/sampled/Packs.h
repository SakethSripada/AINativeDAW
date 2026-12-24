#pragma once

#include "base/Result.h"
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

/** Recorded instruments come in packs. A pack is a folder with a pack.json that lists its sounds and
    says who made the recordings and under which license, and it can be added or removed at any time. */
namespace daw::sampled
{
struct Sound
{
    std::string id;                                     // "pack/name", as devices store it
    std::string name, category, words;
    std::filesystem::path file, folder;                 // the SFZ file, and the pack it belongs to
    bool isRough = false;                               // it plays, but not as well as the others, so lists have it last
};

/** What the people who made the recordings are owed. */
struct Credit
{
    std::string work, author, license, source;
    std::filesystem::path licenseFile;                  // its full text, kept with the pack
};

struct Pack
{
    std::string id, name, version;
    std::filesystem::path folder;
    std::vector<Sound> sounds;
    std::vector<Credit> credits;
};

/** Where a person's own packs are kept and new ones go: the folder that was chosen, or else the one that DAW_SOUNDS names. */
void setPackFolder (const std::filesystem::path&);
std::filesystem::path packFolder();

/** The packs that come with the application. They are only read. Where both have a pack of one name this one counts,
    because the other can only be an older copy, but sounds that just the copy still has are found as well. */
void setApplicationPackFolder (const std::filesystem::path&);

/** Where they are for a program at this place: beside it, or in the resources of its bundle. Empty if there are none. */
std::filesystem::path packsThatCameWith (const std::filesystem::path& program);

/** True for a name that a pack of the application has. */
bool belongsToApplication (const std::string& packId);

/** Fails with what is wrong with the pack. */
Result<Pack> readPack (const std::filesystem::path& folder);

/** Every pack that can be read, by name. Any thread. A pack is read once and then kept until its file changes. */
std::vector<Pack> installedPacks();

/** Another number whenever the packs that installedPacks() finds are no longer the same. Any thread. */
int packsRevision();

/** Takes an id, or a name that only one sound has. A sound that isn't there gives a text that says so. */
Result<Sound> findSound (std::string_view name);

/** Those that have all the words in their name, category or description, the rough ones last. */
std::vector<Sound> searchSounds (std::string_view words);

/** One on each line, or why there is none. */
std::string listSounds (std::string_view words);

/** The credits of every installed pack, ready to be shown. */
std::string creditsText();
}
