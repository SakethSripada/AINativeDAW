#pragma once

#include "library/SoundName.h"
#include <map>
#include <memory>

/** Finding sounds among all that were indexed. */
namespace daw::library
{
/** How a loop counts. */
struct LoopFacts { double tempo = 0, beats = 0; };

/** From the tempo in its name and its length, or from the length alone, as loops are nearly always 1, 2, 4 or 8 bars.
    Nothing for what isn't a loop, or if its length isn't known yet. */
std::optional<LoopFacts> loopFacts (const SoundFacts&, double seconds);

/** One audio file in a folder that the user added. */
struct Sound
{
    juce::String path;                      // whole
    juce::String name;                      // without its extension
    std::string text;                       // what is searched, in lower case: the name, then its folders and type
    SoundFacts facts;
    double seconds = 0;                     // 0 until the file has been looked at, or if it can't be read
    int folder = 0;                         // which of the index's folders it is in
    juce::int64 size = 0, modified = 0;

    juce::File file() const                 { return juce::File (path); }
};

/** A folder with sounds somewhere in it. */
struct Directory
{
    juce::String name;
    std::vector<Directory> directories;
    std::vector<std::size_t> sounds;        // directly in it, as places in the index
    std::size_t count = 0;                  // with all that are deeper
};

/** Everything that is known at one moment. It never changes; a newer one replaces it. */
struct SoundIndex
{
    std::vector<juce::File> folders;
    std::vector<Sound> sounds;              // by folder and path, as people would sort them
    std::vector<Directory> tree;            // one for each folder
    std::map<std::string, std::vector<std::size_t>> byType;     // all loops are under "loop", and what has no type under ""
    bool isComplete = true;                 // false while folders are still being read
};

/** Fills in the tree and the types from the sounds, once those are in order. */
void organize (SoundIndex&);

using SoundIndexPtr = std::shared_ptr<const SoundIndex>;

struct SoundQuery
{
    juce::String words;                     // all of them must be somewhere in the name, folders or type
    std::string type;                       // a type, "loop", or "one shot"
    std::optional<juce::Range<double>> tempo;       // including its end
    std::optional<MusicalKey> key;
    std::vector<bool> folders;              // which of the index's folders count; empty for all of them

    bool isEmpty() const                    { return words.trim().isEmpty() && type.empty() && ! tempo && ! key && folders.empty(); }
};

struct SoundsFound
{
    std::vector<const Sound*> sounds;       // best first; they live as long as the index
    juce::String instead;                   // the words that were searched for, if those asked for found nothing
};

/** Takes a few milliseconds for tens of thousands of sounds. Words that nothing has are
    replaced by the most similar ones that something has. */
SoundsFound search (const SoundIndex&, const SoundQuery&);

/** The types, tempos and keys that most of these sounds have, to narrow a search with. */
struct CommonFacts
{
    std::vector<std::string> types;
    std::vector<int> tempos;
    std::vector<MusicalKey> keys;
};

CommonFacts commonFacts (const std::vector<const Sound*>&, std::size_t mostOfEach);
}
