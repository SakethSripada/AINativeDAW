#pragma once

#include "library/KeptSounds.h"
#include "library/SoundLibrary.h"
#include "ui/library/LibraryItem.h"
#include "ui/theme/Icons.h"
#include <set>

namespace daw::ui
{
/** One line of a list of sounds. */
struct SoundRow
{
    enum class Type
    {
        item,
        branch,         // opens and closes
        heading,        // over the ones that follow
        note,           // says something, such as that nothing was found
        action,         // does something when clicked, by its id
        missing         // files of the project that can't be found
    };

    Type type = Type::item;
    std::string id;                     // of a branch or an action
    juce::String text, detail;
    Icon icon = Icon::none;
    juce::Colour color;                 // of its kind
    int depth = 0;
    bool isOpen = false, isFavorite = false;
    LibraryItem item {};
    juce::File folder {};               // one that the user added
    const char* glyph = nullptr;        // of a device, in place of the icon

    /** Headings and notes only divide the list, so they can't be selected. */
    bool isDivider() const              { return type == Type::heading || type == Type::note; }
};

/** What a list of sounds holds, for the library and the picker alike: kinds and what is in them, the user's own
    files, effects and plugins, or whatever fits the words. Works without a window, so it can be tested. */
class SoundRows
{
public:
    enum class Page { sounds, samples, effects, project };

    /** What is wanted. */
    struct Query
    {
        Page page = Page::sounds;
        std::string place;              // a kind, or "favorites", "recent" or "plugins"; empty for all kinds
        std::string second;             // "electric piano"
        std::string feel, style;        // a character and a genre
        std::string device;             // only presets of this type of device
        bool takesSounds = true, takesEffects = true;       // what a search may find on other pages
        library::SoundQuery files;      // its words are those for everything

        juce::String words() const      { return files.words.trim(); }
        bool isNarrowed() const         { return ! second.empty() || ! feel.empty() || ! style.empty() || files.tempo || files.key || ! files.type.empty(); }
    };

    /** A kind or place with how many sounds it has. */
    struct Place { std::string id; juce::String name; int count = 0; };

    SoundRows (const library::KeptSounds& k, std::set<juce::String>& openBranches) : kept (k), open (openBranches) {}

    static constexpr const char* addFolder = "addFolder";           // the ids of actions
    static constexpr const char* findPlugins = "findPlugins", *pluginFolders = "pluginFolders";

    Query query;

    void setSounds (library::SoundIndexPtr, std::vector<library::SoundLibrary::Folder>);
    void setProjectFiles (std::vector<juce::File> used, int missing);

    /** Kinds that open in place, for a narrow list. */
    void listAsTree();
    /** Only what the query's place holds, for a list with the places beside it. */
    void listPlace();

    const std::vector<SoundRow>& rows() const               { return list; }
    const LibraryItem* itemAt (int row) const;
    void toggle (int branch);

    /** Favorites, recent, the kinds that have anything, and plugins. */
    std::vector<Place> places (Page) const;

    /** What a kind divides into: "piano", "electric piano". */
    std::vector<Place> seconds (Page, const std::string& kind) const;

    /** To narrow a search among files with, most common first. */
    const library::CommonFacts& suggestions() const         { return common; }

    /** The next ones below a row, and the one above it, which are the likeliest to be heard next. Recorded ones that
        are listed follow, as reading those takes longest. */
    std::vector<library::SoundEntry> around (int row, int count) const;

private:
    using Entries = std::vector<library::SoundEntry>;

    const library::KeptSounds& kept;
    std::set<juce::String>& open;
    library::SoundIndexPtr index = std::make_shared<const library::SoundIndex>();
    std::vector<library::SoundLibrary::Folder> folders;
    std::vector<juce::File> used;
    int numMissing = 0;

    std::vector<SoundRow> list;
    library::SoundsFound found;
    library::CommonFacts common;

    void clear();
    bool addBranch (std::string id, const juce::String& text, Icon, int depth, int count, juce::Colour = {});
    void addHeading (const juce::String&, int depth = 0);
    void addNote (const juce::String&, int depth = 0);
    void addEntry (const library::SoundEntry&, int depth, bool showsKind);
    void addEntries (const Entries&, int depth, bool showsKind);
    void addSound (const library::Sound&, int depth);
    void addKept (const std::vector<std::string>& ids, Page, int depth);
    void addKind (const std::string& kind, int depth);
    void addPlugins (const Entries&, const std::string& id, int depth);
    void addPluginActions (bool isFirstSearch, int depth);
    void addDirectory (const library::Directory&, const std::string& id, int depth);

    void listSounds();
    void listSamples();
    void addSoundFolder (const library::SoundLibrary::Folder&);
    void listEffects();
    void listProject();
    void listFound();
    bool addFoundEntries (Page, const juce::String& heading);
    void addFoundFiles (std::size_t most, const juce::String& heading);

    Entries entriesOf (const std::string& place, Page) const;
    bool fits (const library::SoundEntry&) const;
    const library::Sound* soundAt (const std::string& path) const;
};

/** "4 bars  142 BPM" for a loop, "0.4 s" for anything else, for the end of a row. */
juce::String soundDetail (const library::SoundFacts&, double seconds);

/** The kind that a song still lacks, in the order in which most songs are made: drums, bass, keys, synth. Empty if it has all of them. */
std::string missingKind (const std::set<std::string>& kindsInSong);
}
