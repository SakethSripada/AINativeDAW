#pragma once

#include "devices/Catalog.h"
#include "library/SoundLibrary.h"
#include "plugins/PluginLibrary.h"
#include "ui/browser/BrowserItem.h"
#include "ui/browser/PresetShelf.h"
#include "ui/theme/Icons.h"
#include <set>

namespace daw::ui
{
/** One line of the browser. */
struct BrowserRow
{
    enum class Type
    {
        branch,         // opens and closes
        item,
        note,           // says something, such as that a folder is being read
        action,         // does something when clicked
        missing,        // files of the project that can't be found
        heading,        // over the devices of one category
        gap             // space between two groups
    };

    /** Headings and gaps only divide the list, so they can't be selected. */
    bool isDivider() const              { return type == Type::heading || type == Type::gap; }

    Type type = Type::item;
    juce::String id;                    // of a branch or action
    juce::String text, detail;
    Icon icon = Icon::none;
    int depth = 0;
    bool isOpen = false;
    const library::Sound* sound = nullptr;
    const PresetShelf::Entry* preset = nullptr;
    const devices::DeviceType* device = nullptr;
    const juce::PluginDescription* plugin = nullptr;
    juce::File file;                    // of the project, or of a folder that was added
};

/** What the browser lists: sounds by type and by folder, devices, presets and the project's own
    files, or whatever fits a search. Works without a window, so it can be tested. */
class BrowserTree
{
public:
    BrowserTree (tracktion::Engine& e, std::set<juce::String>& openBranches) : engine (e), open (openBranches) {}

    static constexpr const char* addFolder = "addFolder";       // the id of an action

    /** Search text, and what the chips narrow it to. */
    library::SoundQuery query;

    void setSounds (library::SoundIndexPtr, std::vector<library::SoundLibrary::Folder>);
    void setProjectFiles (std::vector<juce::File> used, int missing);
    void rebuild();                     // after the query, a branch or the presets changed

    const std::vector<BrowserRow>& rows() const         { return list; }
    void toggle (const BrowserRow& branch);

    /** Nothing for rows that can't be placed. */
    std::optional<BrowserItem> itemAt (int row) const;

    /** To narrow the search with, most common first. The ones in use aren't among them. */
    const library::CommonFacts& suggestions() const     { return common; }

    /** The words that were searched for in place of ones that nothing has. */
    const juce::String& searchedInstead() const         { return found.instead; }

private:
    tracktion::Engine& engine;
    std::set<juce::String>& open;
    library::SoundIndexPtr index = std::make_shared<const library::SoundIndex>();
    std::vector<library::SoundLibrary::Folder> folders;
    PresetShelf shelf;
    std::vector<plugins::PluginLibrary::Group> plugins;
    std::vector<juce::File> used;
    int numMissing = 0;

    std::vector<BrowserRow> list;
    library::SoundsFound found;
    library::CommonFacts common;

    bool addBranch (const juce::String& id, const juce::String& text, Icon, int depth, const juce::String& detail = {});
    void addSound (const library::Sound&, int depth);
    void addDevices (bool instruments, int depth, const juce::StringArray& words);
    void addPlugins (int depth, const juce::StringArray& words);
    void addPlugin (const juce::PluginDescription&, const juce::String& detail, int depth);
    void addFavorites (int depth);
    void addPreset (const PresetShelf::Entry&, int depth);
    void addPresets();
    void addDirectory (const library::Directory&, const juce::String& id, int depth);
    void listEverything();
    void listFound();
};

/** "0.4 s" or "142" beats per minute, for the end of a row. */
juce::String soundDetail (const library::Sound&);
}
