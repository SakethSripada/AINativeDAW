#pragma once

#include "library/PresetText.h"
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string_view>

/** Every sound there is to choose from, whatever makes it: presets, recordings, bare instruments and effects,
    and plugins. Lists, commands and agents all see the same ones in the same order. */
namespace daw::library
{
struct SoundEntry
{
    enum class Type { instrument, kit, drum, loop, effect, plugin } type = Type::instrument;
    std::string id, name;                               // the id is saved with the track that plays it
    std::string kind, second;                           // "keys", "electric piano". See SoundKinds.h
    std::string track;                                  // what a track that plays it is called
    std::vector<std::string> words;
    bool isFavorite = false;
    bool isRough = false;                               // it plays, but not as well as others, so lists have it last
    bool canHear = true;
    std::string whyNot;                                 // why it can't be heard: its pack is missing, or it plays only what it is given
    std::optional<int> root;                            // where its notes are written: C2 for a bass
    std::optional<double> tempo, bars;                  // of a loop
    std::string key;
    std::filesystem::path file;
};

/** Message thread. */
class Catalog
{
public:
    static Catalog& get();

    /** Those that every word fits, the best first, and all in their usual order without words. The kind can be
        empty: then these are the sounds, without effects. What a missing pack takes away is left out. */
    std::vector<SoundEntry> search (std::string_view query, std::string_view kind = {});

    /** For when that finds nothing: those that as many of the words fit as possible. */
    std::vector<SoundEntry> closest (std::string_view query, std::string_view kind = {});

    std::optional<SoundEntry> find (std::string_view id);

    /** Takes an id, or a name that says clearly enough which sound is meant. Otherwise the error helps to choose. */
    Result<SoundEntry> choose (std::string_view idOrName);

    /** The sounds of the same kind in their usual order, itself included, to step through. */
    std::vector<SoundEntry> neighbors (std::string_view id);

    /** The drums of a kit by their keys. Empty for anything else. */
    std::map<int, std::string> keyNames (std::string_view id);

    /** What to load to play a sound, or to hear it before that. Nothing for a plugin. */
    std::optional<presets::Preset> presetOf (std::string_view id);

    /** The library knows nothing about plugins, so whoever does tells it which there are. */
    void setPlugins (std::vector<SoundEntry>);

    /** By their ids. See KeptSounds. */
    void setFavorites (const std::vector<std::string>& ids)     { favorites = { ids.begin(), ids.end() }; }

    /** The kinds that search() takes, for messages. */
    static std::string kindNames();

private:
    struct Item
    {
        SoundEntry entry;
        presets::Preset preset;                         // for plugins only what a search looks at
        int order = 0;                                  // among those of its kind
        bool isListed = true;                           // not if a preset in the list plays the same
    };

    std::vector<Item> items;
    std::map<juce::String, std::size_t> places;         // of the ids, in lower case
    std::vector<SoundEntry> plugins;
    std::set<std::string> favorites;
    int presetsRevision = -1, packsRevision = -1;
    bool isStale = true;

    void refresh();
    const Item* itemFor (std::string_view id) const;
    SoundEntry entryOf (const Item&) const;
    std::vector<SoundEntry> sorted (std::vector<std::pair<int, const Item*>>) const;
};
}
