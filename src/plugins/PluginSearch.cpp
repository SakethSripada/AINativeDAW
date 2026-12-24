#include "PluginFormats.h"
#include "PluginLibrary.h"
#include "scan/ScanProcess.h"

namespace daw::plugins
{
namespace
{
/** A bundle is as new as the newest file in it. An installer can replace the code and leave the folder's own time. */
juce::int64 newestIn (const juce::File& file)
{
    auto newest = file.getLastModificationTime().toMilliseconds();
    if (! file.isDirectory() || file.isSymbolicLink()) return newest;

    for (const auto& entry : juce::RangedDirectoryIterator (file, false, "*", juce::File::findFilesAndDirectories))
        if (entry.getFile().getFileName() != "Resources")
            newest = juce::jmax (newest, newestIn (entry.getFile()));

    return newest;
}

/** Bundles are listed here, because the format reads all of them to do so. */
juce::StringArray lv2BundlesIn (const juce::FileSearchPath& folders)
{
    juce::StringArray bundles;
    for (int i = 0; i < folders.getNumPaths(); ++i)
        for (const auto& entry : juce::RangedDirectoryIterator (folders[i], false, "*.lv2", juce::File::findDirectories))
            if (entry.getFile().getChildFile ("manifest.ttl").existsAsFile()) bundles.addIfNotAlreadyThere (entry.getFile().getFullPathName());
    return bundles;
}
}

juce::int64 stampOf (const juce::String& fileOrId)
{
    return juce::File::isAbsolutePath (fileOrId) ? newestIn (juce::File (fileOrId)) : 0;
}

//==============================================================================
/** Runs a search, and tells listeners about it on the message thread. */
class PluginLibrary::Scan final : private juce::Thread, private juce::Timer
{
public:
    Scan (PluginLibrary& l, ScanOptions o) : Thread ("Plugin scan"), library (l), options (std::move (o)), folders (l.folders)
    {
        startTimerHz (5);
        startThread();
    }

    ~Scan() override
    {
        *isAlive = false;
        stopThread (-1);
    }

private:
    PluginLibrary& library;
    const ScanOptions options;
    const juce::FileSearchPath folders;
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only

    void run() override
    {
        auto found = library.search (options, folders, [this] { return threadShouldExit(); });
        juce::MessageManager::callAsync ([alive = isAlive, &l = library, found] { if (*alive) l.finish (found); });
    }

    void timerCallback() override           { library.sendChangeMessage(); }
};

void PluginLibrary::startScan (const ScanOptions& options)
{
    if (isScanning()) return;
    { const std::scoped_lock hold (mutex); state = {}; }
    scan = std::make_shared<Scan> (*this, options);
    sendChangeMessage();
}

void PluginLibrary::stopScan()
{
    if (scan == nullptr) return;
    scan.reset();
    change ([] {});
    sendChangeMessage();
}

ScanProgress PluginLibrary::progress() const
{
    const std::scoped_lock hold (mutex);
    return state;
}

ScanResult PluginLibrary::scanNow (const ScanOptions& options)
{
    stopScan();
    finish (search (options, folders, {}));
    return result;
}

void PluginLibrary::finish (ScanResult found)
{
    scan.reset();
    result = std::move (found);

    // Written now, or a program that crashes soon would have to search again.
    change ([] {});
    engine.getPluginManager().knownPluginList.dispatchPendingMessages();
    engine.getPropertyStorage().getPropertiesFile().saveIfNeeded();
    reviveMissing (false);
    sendChangeMessage();
}

//==============================================================================
/** On any thread. */
ScanResult PluginLibrary::search (const ScanOptions& options, const juce::FileSearchPath& more, const std::function<bool()>& shouldStop)
{
    struct Candidate { juce::AudioPluginFormat* format; juce::String file; };

    auto& manager = engine.getPluginManager();
    auto& known = manager.knownPluginList;
    std::vector<Candidate> candidates;
    std::set<juce::String> seen;

    for (auto& name : formatNames())
        for (auto* format : manager.pluginFormatManager.getFormats())
        {
            if (format->getName() != name) continue;

            // Audio Units have no folders: the system lists all of them, wherever we ask it to look.
            const auto usual = format->getDefaultLocationsToSearch();
            if (! options.includeUsualFolders && usual.getNumPaths() == 0) continue;

            auto folders = options.includeUsualFolders ? usual : juce::FileSearchPath();
            folders.addPath (more);
            folders.addPath (options.folders);
            folders.removeRedundantPaths();
            for (auto& file : name == "LV2" ? lv2BundlesIn (folders) : format->searchPathsForPlugins (folders, true, true))
                if (seen.insert (name + ":" + file).second) candidates.push_back ({ format, file });
        }

    // An update may have repaired what crashed.
    std::set<juce::String> stillRefused;
    {
        const std::scoped_lock hold (mutex);
        for (auto& [id, r] : refused)
            if (options.retryBlocked || stampOf (r.plugin.fileOrIdentifier) != r.stamp) pardoned.insert (id);
        for (auto& id : pardoned) refused.erase (id);
        for (auto& [id, r] : refused) stillRefused.insert (id);
    }

    ScanResult found;
    Examiner examiner;
    const auto isStopping = [&] { return shouldStop && shouldStop(); };

    const auto typesIn = [&] (const Examined& e)
    {
        std::vector<juce::PluginDescription> types;
        for (auto& d : known.getTypes()) if (d.pluginFormatName == e.format && e.plugins.contains (d.createIdentifierString())) types.push_back (d);
        return types;
    };

    for (std::size_t i = 0; i < candidates.size() && ! isStopping(); ++i)
    {
        auto& [format, file] = candidates[i];
        Examined now { file, format->getName(), stampOf (file), {}, juce::Time::getCurrentTime(), {} };
        std::optional<Examined> before;

        {
            const std::scoped_lock hold (mutex);
            state = { (float) i / (float) candidates.size(), format->getNameOfPluginFromIdentifier (file) };
            if (const auto place = files.find (keyOf (now)); place != files.end()) before = place->second;
        }

        const auto typesBefore = before ? typesIn (*before) : std::vector<juce::PluginDescription>();

        if (before && before->stamp == now.stamp && ! options.examineAgain)
        {
            const auto missing = std::count_if (before->plugins.begin(), before->plugins.end(), [&] (auto& id) { return stillRefused.count (id) > 0; });
            const bool isComplete = (int) typesBefore.size() + missing == before->plugins.size();
            const bool isCurrent = juce::File::isAbsolutePath (file) || std::none_of (typesBefore.begin(), typesBefore.end(), [&f = format] (auto& d) { return f->pluginNeedsRescanning (d); });
            if (before->problem ? ! options.retryBlocked : isComplete && isCurrent) continue;
        }

        const auto answer = examiner.examine (now.format, file, options.limit, shouldStop);
        if (answer.outcome == Examiner::Outcome::stopped) break;

        if (answer.outcome == Examiner::Outcome::notStarted)
        {
            found.problem = "the search could not start the program that examines plugins";
            break;
        }

        // Many LV2 bundles only hold presets or descriptions for others.
        if (answer.outcome == Examiner::Outcome::crashed)       now.problem = Blocked::Reason::crashed;
        else if (answer.outcome == Examiner::Outcome::hung)     now.problem = Blocked::Reason::hung;
        else if (answer.found.empty() && now.format != "LV2")   now.problem = Blocked::Reason::unusable;

        if (now.problem) now.detail = answer.detail;

        for (auto& d : answer.found) now.plugins.addIfNotAlreadyThere (d.createIdentifierString());
        for (auto& d : typesBefore) if (! now.plugins.contains (d.createIdentifierString())) known.removeType (d);

        for (auto& d : answer.found)
        {
            if (stillRefused.count (d.createIdentifierString()) > 0) continue;
            const bool isNew = std::none_of (typesBefore.begin(), typesBefore.end(), [&] (auto& t) { return t.name == d.name; });
            known.addType (d);
            if (isNew) found.added.addIfNotAlreadyThere (d.name);
        }

        if (now.problem) found.blocked.addIfNotAlreadyThere (juce::File::createFileWithoutCheckingPath (file).getFileNameWithoutExtension());
        const std::scoped_lock hold (mutex);
        news[keyOf (now)] = files[keyOf (now)] = now;
    }

    if (isStopping() || ! options.includeUsualFolders) return found;

    // What isn't there any more. A folder that can't be reached now, such as one on another disk, comes back with the next search.
    std::vector<Examined> gone;
    {
        const std::scoped_lock hold (mutex);
        for (auto& [key, f] : files)
            if (seen.count (key) == 0 && ! (juce::File::isAbsolutePath (f.file) && juce::File (f.file).exists())) gone.push_back (f);
        for (auto& f : gone)
        {
            files.erase (keyOf (f));
            news[keyOf (f)] = std::nullopt;
        }
    }

    for (auto& f : gone)
        for (auto& d : typesIn (f))
        {
            known.removeType (d);
            found.removed.addIfNotAlreadyThere (d.name);
        }

    // Earlier versions kept no records. What only they knew of goes too if it isn't there.
    juce::StringArray recorded;
    {
        const std::scoped_lock hold (mutex);
        for (auto& [key, f] : files) recorded.addArray (f.plugins);
    }

    for (auto& d : known.getTypes())
        if (! recorded.contains (d.createIdentifierString()) && ! (juce::File::isAbsolutePath (d.fileOrIdentifier) && juce::File (d.fileOrIdentifier).exists()))
        {
            known.removeType (d);
            found.removed.addIfNotAlreadyThere (d.name);
        }

    return found;
}
}
