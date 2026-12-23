#include "PluginLibrary.h"

namespace daw::plugins
{
namespace
{
int preference (const juce::PluginDescription& d)       { return d.pluginFormatName == "VST3" ? 0 : 1; }

juce::String fullName (const juce::PluginDescription& d) { return d.manufacturerName + " " + d.name; }

std::string listNames (const std::vector<const juce::PluginDescription*>& list)
{
    std::string text;
    for (std::size_t i = 0; i < std::min<std::size_t> (list.size(), 8); ++i) text += (i == 0 ? "" : ", ") + list[i]->name.toStdString();
    return text + (list.size() > 8 ? " and " + std::to_string (list.size() - 8) + " more" : "");
}
}

bool startScanProcess (const juce::String& commandLine)
{
    return te::PluginManager::startChildProcessPluginScan (commandLine);
}

std::vector<juce::PluginDescription> installed (te::Engine& engine)
{
    std::vector<juce::PluginDescription> list;
    for (auto& d : engine.getPluginManager().knownPluginList.getTypes()) list.push_back (d);

    const auto key = [] (const juce::PluginDescription& d) { return std::tuple (d.name.toLowerCase(), d.manufacturerName.toLowerCase(), d.isInstrument); };
    std::stable_sort (list.begin(), list.end(), [&] (auto& a, auto& b) { return std::tuple_cat (key (a), std::tuple (preference (a))) < std::tuple_cat (key (b), std::tuple (preference (b))); });
    list.erase (std::unique (list.begin(), list.end(), [&] (auto& a, auto& b) { return key (a) == key (b); }), list.end());
    return list;
}

Result<juce::PluginDescription> find (te::Engine& engine, std::string_view name)
{
    const auto wanted = juce::String (juce::CharPointer_UTF8 (std::string (name).c_str())).trim();
    const auto list = installed (engine);
    std::vector<const juce::PluginDescription*> partial;

    for (auto& d : list)
    {
        if (d.name.equalsIgnoreCase (wanted) || fullName (d).equalsIgnoreCase (wanted) || d.createIdentifierString() == wanted) return d;
        if (wanted.isNotEmpty() && fullName (d).containsIgnoreCase (wanted)) partial.push_back (&d);
    }

    if (partial.size() == 1) return *partial.front();
    if (partial.empty()) return Error { "there is no plugin '" + std::string (name) + "' installed" };
    return Error { "'" + std::string (name) + "' could be " + listNames (partial) };
}

//==============================================================================
juce::StringArray scan (te::Engine& engine, const ScanOptions& options, const std::function<void (ScanProgress)>& onProgress, const std::function<bool()>& shouldStop)
{
    auto& manager = engine.getPluginManager();
    manager.setUsesSeparateProcessForScanning (true);
    if (options.retryFailed) manager.knownPluginList.clearBlacklistedFiles();

    const auto isStopping = [&] { return shouldStop && shouldStop(); };
    const int numFormats = manager.pluginFormatManager.getNumFormats();
    juce::StringArray failed;

    for (int i = 0; i < numFormats && ! isStopping(); ++i)
    {
        auto& format = *manager.pluginFormatManager.getFormat (i);
        if (! format.canScanForPlugins()) continue;

        // Audio Units have no folders: the system lists all of them, wherever we ask it to look.
        const auto usualFolders = format.getDefaultLocationsToSearch();
        if (! options.includeUsualFolders && usualFolders.getNumPaths() == 0) continue;

        auto folders = options.includeUsualFolders ? usualFolders : juce::FileSearchPath();
        folders.addPath (options.folders);
        juce::PluginDirectoryScanner scanner (manager.knownPluginList, format, folders, true, {});
        juce::String current;

        do
        {
            if (onProgress) onProgress ({ ((float) i + scanner.getProgress()) / (float) numFormats, scanner.getNextPluginFileThatWillBeScanned() });
        }
        while (! isStopping() && scanner.scanNextFile (true, current));

        failed.addArray (scanner.getFailedFiles());
    }

    manager.knownPluginList.scanFinished();
    return failed;
}

Scan::Scan (te::Engine& e, const ScanOptions& o, std::function<void (juce::StringArray)> callback)
    : Thread ("Plugin scan"), engine (e), options (o), onFinished (std::move (callback))
{
    startThread();
}

Scan::~Scan()
{
    *isAlive = false;
    signalThreadShouldExit();
    if (auto& abort = engine.getPluginManager().abortCurrentPluginScan) abort();
    stopThread (-1);
}

ScanProgress Scan::progress() const
{
    const std::scoped_lock hold (mutex);
    return state;
}

void Scan::run()
{
    const auto failed = scan (engine, options,
                              [this] (ScanProgress p) { const std::scoped_lock hold (mutex); state = std::move (p); },
                              [this] { return threadShouldExit(); });

    juce::MessageManager::callAsync ([alive = isAlive, callback = onFinished, failed] { if (*alive) callback (failed); });
}
}
