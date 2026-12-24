#include "PluginLibraryCommands.h"
#include "base/Text.h"
#include "devices/Catalog.h"
#include "plugins/PluginLibrary.h"

namespace daw::commands
{
namespace
{
using plugins::PluginLibrary;

constexpr std::size_t longestList = 40;

PluginLibrary& libraryOf (Transaction& t)       { return PluginLibrary::of (t.project.edit().engine); }
juce::String toJuce (std::string_view text)     { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

/** "Hall" by "Some Maker", Reverb, VST3. */
std::string line (const PluginLibrary& library, const juce::PluginDescription& d)
{
    return quoteText (d.name.toStdString()) + " by " + quoteUnlessWord (d.manufacturerName.toStdString()) + ", " + (d.isInstrument ? "instrument, " : "")
             + (plugins::kindOf (d) == plugins::PluginKind::instrument ? "" : plugins::nameOf (plugins::kindOf (d)).toLowerCase().toStdString() + ", ") + d.pluginFormatName.toStdString()
             + (library.isFavorite (d) ? ", favorite" : "");
}
}

Result<Ok> PluginScan::run (Transaction& t, const Args& a)
{
    auto& library = libraryOf (t);
    if (a.stop)
    {
        t.whenDone ([&library]() -> Status { library.stopScan(); return Ok {}; });
        return Ok {};
    }

    if (library.isScanning()) return Error { "a search is running already; read('plugins.scan') tells how far it is" };
    t.whenDone ([&library, again = a.again]() -> Status
    {
        library.startScan ({ .retryBlocked = again, .examineAgain = again });
        return Ok {};
    });
    t.notice ("looking for plugins; read('plugins.scan') tells how far it is");
    return Ok {};
}

Result<Ok> PluginRetry::run (Transaction& t, const Args& a)
{
    auto& library = libraryOf (t);
    if (const auto blocked = library.matchBlocked (a.name); ! blocked) return blocked.error();
    t.whenDone ([&library, name = a.name]() -> Status
    {
        if (const auto freed = library.unblock (name); ! freed) return freed.error();
        library.startScan ({});
        return Ok {};
    });
    return Ok {};
}

Result<Ok> PluginFolder::run (Transaction& t, const Args& a)
{
    auto& library = libraryOf (t);
    if (! juce::File::isAbsolutePath (toJuce (a.folder))) return Error { "the folder needs its whole path" };
    const juce::File folder (toJuce (a.folder));

    // Plugins are programs, so where they come from is as delicate as which files may be read.
    if (t.mayUseFile && ! t.mayUseFile (folder)) return Error { folder.getFullPathName().toStdString() + " is not in a folder that agents may use" };
    if (a.use && ! folder.isDirectory()) return Error { "there is no folder " + folder.getFullPathName().toStdString() };

    t.whenDone ([&library, folder, use = a.use]() -> Status
    {
        juce::FileSearchPath folders;
        for (int i = 0; i < library.userFolders().getNumPaths(); ++i)
            if (library.userFolders()[i] != folder) folders.add (library.userFolders()[i]);
        if (use) folders.add (folder);
        library.setUserFolders (folders);
        return Ok {};
    });

    return Ok {};
}

Result<Ok> DeviceFavorite::run (Transaction& t, const Args& a)
{
    auto& library = libraryOf (t);
    const auto id = a.type.plugin ? PluginLibrary::favoriteId (*a.type.plugin) : PluginLibrary::favoriteId (a.type.id);
    t.whenDone ([&library, id, on = a.on]() -> Status { library.setFavorite (id, on); return Ok {}; });
    return Ok {};
}

//==============================================================================
std::string listInstalledPlugins (te::Engine& engine, std::string_view words)
{
    const auto& library = PluginLibrary::of (engine);
    const auto wanted = juce::StringArray::fromTokens (toJuce (words), " ", {});
    std::string text;
    std::size_t count = 0;

    for (auto& d : library.installed())
    {
        const auto about = d.manufacturerName + " " + d.name + " " + plugins::nameOf (plugins::kindOf (d)) + " " + d.category + " " + d.pluginFormatName + (d.isInstrument ? " instrument" : " effect") + (library.isFavorite (d) ? " favorite" : "");
        if (std::all_of (wanted.begin(), wanted.end(), [&] (auto& w) { return about.containsIgnoreCase (w); }) && ++count <= longestList)
            text += (text.empty() ? "" : "\n") + line (library, d);
    }

    if (count == 0) return "no installed plugin matches" + std::string (library.installed().empty() ? "; plugin.scan() looks for plugins" : "");
    return text + (count > longestList ? "\n... " + std::to_string (count - longestList) + " more; use more words" : "");
}

std::string listBlockedPlugins (te::Engine& engine)
{
    std::string text;
    for (auto& b : PluginLibrary::of (engine).blocked())
        text += (text.empty() ? "" : "\n") + quoteText (b.name.toStdString()) + ", " + b.format.toStdString() + ": " + b.explanation() + ". " + quoteText (b.file.toStdString());
    return text.empty() ? "no plugin is blocked" : text + "\nplugin.retry('name') uses one again";
}

std::string listFavorites (te::Engine& engine)
{
    const auto& library = PluginLibrary::of (engine);
    std::string text;
    for (auto& type : devices::catalog())
        if (library.isFavorite (PluginLibrary::favoriteId (type.id))) text += (text.empty() ? "" : "\n") + std::string (type.id);
    for (auto& d : library.installed())
        if (library.isFavorite (d)) text += (text.empty() ? "" : "\n") + line (library, d);
    return text.empty() ? "none" : text;
}

std::string describePluginScan (te::Engine& engine)
{
    const auto& library = PluginLibrary::of (engine);
    if (library.isScanning())
    {
        const auto now = library.progress();
        return "looking, " + std::to_string (juce::roundToInt (now.done * 100.0f)) + "%, at " + quoteText (now.current.toStdString());
    }

    const auto blocked = library.blocked().size();
    return "not running; the last search: " + library.lastResult().toString() + ". " + std::to_string (library.installed().size()) + " plugins"
             + (blocked > 0 ? ", " + std::to_string (blocked) + " blocked, see read('plugins.blocked')" : "");
}

void addPluginLibraryCommands (Registry& r)
{
    r.add<PluginScan>();
    r.add<PluginRetry>();
    r.add<PluginFolder>();
    r.add<DeviceFavorite>();
}
}
