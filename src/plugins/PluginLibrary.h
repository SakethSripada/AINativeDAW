#pragma once

#include "base/Result.h"
#include "plugins/PluginKinds.h"
#include <tracktion_engine/tracktion_engine.h>
#include <set>

/** Third-party plugins: finding them, and what is known about them without loading them. */
namespace daw::plugins
{
namespace te = tracktion;

/** Call first in main(). Plugins are examined in a second copy of this program, so one that
    crashes or hangs can't take the application with it. True means this is that copy: run
    the message loop, do nothing else, and it quits by itself. */
bool startScanProcess (const juce::String& commandLine);

/** A file that isn't used, and why. */
struct Blocked
{
    enum class Reason
    {
        crashed,            // while it was examined
        hung,
        unusable,           // nothing in it could be loaded, for example because it is made for another system
        crashedHere         // it took this program down while a project loaded it
    };

    juce::String name, file, format;
    Reason reason = Reason::crashed;
    juce::Time since;
    juce::String detail {};                             // what the system said about it, if it said something

    /** "crashed while it was examined". */
    std::string explanation() const;
};

/** Changes with the file, so it tells whether a plugin was updated. 0 for one that isn't a file. */
juce::int64 stampOf (const juce::String& fileOrId);

struct ScanOptions
{
    juce::FileSearchPath folders;                       // as well as the usual ones and the user's own
    bool includeUsualFolders = true;
    bool retryBlocked = false;                          // they are otherwise skipped until their file changes
    bool examineAgain = false;                          // also what is known and hasn't changed
    std::chrono::milliseconds limit = std::chrono::seconds (60);        // for each file
};

struct ScanProgress
{
    float done = 0;                                     // 0 to 1
    juce::String current;                               // the plugin being examined
};

/** What a search changed. */
struct ScanResult
{
    juce::StringArray added, removed, blocked;          // names; the last ones of files
    std::string problem;                                // why the search ended early
    std::string toString() const;
};

/** Everything that is known about the plugins on this computer. Each engine has one, which remembers
    it for the next start. Message thread only, except where it says otherwise. */
class PluginLibrary final : public juce::ChangeBroadcaster
{
public:
    /** The one of this engine. */
    static PluginLibrary& of (te::Engine&);

    explicit PluginLibrary (te::Engine&);
    ~PluginLibrary() override;

    //==============================================================================
    /** Every plugin that was found, sorted by name. One entry for each product: of those installed in
        several formats, the first of formatNames(). */
    std::vector<juce::PluginDescription> installed() const;

    /** The same, with an entry for each format. */
    std::vector<juce::PluginDescription> inEveryFormat() const;

    /** The installed ones in groups, both sorted by name: by maker, or by what they are for. */
    struct Group { juce::String name; std::vector<juce::PluginDescription> plugins; };
    std::vector<Group> byMaker() const;
    std::vector<Group> byKind() const;

    /** Accepts any part of the name that fits only one plugin, with or without the maker and the
        format: "serum 2", "valhalla room", "surge clap". */
    Result<juce::PluginDescription> find (std::string_view name) const;

    //==============================================================================
    /** Looks for new and updated plugins on a background thread, and forgets those that are gone.
        Listeners hear of its progress. Does nothing while a search is running. */
    void startScan (const ScanOptions&);
    void stopScan();
    bool isScanning() const                             { return scan != nullptr; }
    ScanProgress progress() const;

    /** What the last search found. */
    const ScanResult& lastResult() const                { return result; }

    /** The same while the caller waits. For tests and tools. */
    ScanResult scanNow (const ScanOptions&);

    //==============================================================================
    std::vector<Blocked> blocked() const;

    /** The one that this description or file belongs to. */
    std::optional<Blocked> findBlocked (const juce::String& fileOrId) const;

    /** By a part of its name, or its file. */
    Result<Blocked> matchBlocked (std::string_view name) const;

    /** Lets it be used again. The next search examines it. */
    Result<Blocked> unblock (std::string_view name);

    /** For a plugin that crashed this program: it isn't used until it is unblocked or its file changes. */
    void refuse (const juce::PluginDescription&);

    //==============================================================================
    /** Favorites are kept by maker and name, so they last when a plugin is updated or used in another format.
        Built-in devices are marked by their id. */
    bool isFavorite (const juce::PluginDescription& d) const    { return isFavorite (favoriteId (d)); }
    bool isFavorite (const juce::String& id) const              { return favorites.count (id) > 0; }
    bool hasFavorites() const                                   { return ! favorites.empty(); }
    void setFavorite (const juce::String& id, bool);
    static juce::String favoriteId (const juce::PluginDescription& d)   { return "plugin:" + d.manufacturerName + "/" + d.name; }
    static juce::String favoriteId (std::string_view device)            { return "device:" + juce::String (device.data(), device.size()); }

    /** Folders that are searched as well as the usual ones. */
    const juce::FileSearchPath& userFolders() const     { return folders; }
    void setUserFolders (const juce::FileSearchPath&);

    /** Forgets everything, as if this were the first start. */
    void forgetAll();

private:
    class Scan;
    struct Lifetime;

    /** What was found out about a file, so that it is only examined again once it has changed. */
    struct Examined
    {
        juce::String file, format;
        juce::int64 stamp = 0;
        std::optional<Blocked::Reason> problem;
        juce::Time when;
        juce::StringArray plugins;                      // the identifiers of what is in it
        juce::String detail {};                         // of the problem
    };

    te::Engine& engine;
    std::shared_ptr<Scan> scan;
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);
    ScanResult result;
    std::set<juce::String> favorites;
    juce::FileSearchPath folders;

    mutable std::mutex mutex;                           // for what a search changes on its thread
    std::map<juce::String, Examined> files;             // by format and file

    /** A single plugin that crashed this program. Others in its file go on being used. */
    struct Refused
    {
        juce::PluginDescription plugin;
        juce::int64 stamp = 0;
        juce::Time since;
    };

    std::map<juce::String, Refused> refused;            // by identifier

    /** What a search found out and isn't in the file yet: records of files, none for one that is gone, and
        plugins that were refused before their update. */
    std::map<juce::String, std::optional<Examined>> news;
    std::set<juce::String> pardoned;
    ScanProgress state;

    ScanResult search (const ScanOptions&, const juce::FileSearchPath& more, const std::function<bool()>& shouldStop);
    void finish (ScanResult);
    juce::File file() const;
    void change (const std::function<void()>& edit);
    void read();
    void write();
    std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription&, double sampleRate, int blockSize, juce::String& error);
    void reviveMissing (bool alsoFailed);

    static juce::String keyOf (const Examined& e)       { return e.format + ":" + e.file; }
};
}
