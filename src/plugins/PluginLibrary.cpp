#include "PluginLibrary.h"
#include "CrashNote.h"
#include "LoadGuard.h"
#include "PluginCode.h"
#include "PluginFormats.h"
#include "clap/ClapFormat.h"
#include "scan/ScanProcess.h"

namespace daw::plugins
{
namespace
{
juce::String fullName (const juce::PluginDescription& d)    { return d.manufacturerName + " " + d.name; }

/** "a, b and 3 more". */
std::string listNames (const juce::StringArray& names)
{
    constexpr int most = 8;
    return juce::StringArray (names.begin(), juce::jmin (most, names.size())).joinIntoString (", ").toStdString()
             + (names.size() > most ? " and " + std::to_string (names.size() - most) + " more" : "");
}

juce::String nameOfFile (const juce::String& file)
{
    return juce::File::isAbsolutePath (file) ? juce::File (file).getFileNameWithoutExtension() : file.fromLastOccurrenceOf ("/", false, false);
}
}

bool startScanProcess (const juce::String& commandLine)     { return becomeScanProcess (commandLine); }

std::string Blocked::explanation() const
{
    switch (reason)
    {
        case Reason::crashed:       return "crashed while it was examined";
        case Reason::hung:          return "didn't answer while it was examined";
        case Reason::unusable:      return "could not be loaded" + (detail.isEmpty() ? "; it may be damaged or made for another system" : ": " + detail.toStdString());
        case Reason::crashedHere:   return "crashed this program";
    }

    return {};
}

std::string ScanResult::toString() const
{
    std::string text;
    const auto add = [&] (const juce::StringArray& names, const char* what) { if (! names.isEmpty()) text += (text.empty() ? "" : "; ") + std::to_string (names.size()) + what + listNames (names); };
    add (added, " new: ");
    add (removed, " gone: ");
    add (blocked, " blocked: ");
    if (! problem.empty()) text += (text.empty() ? "" : "; ") + problem;
    return text.empty() ? "nothing new" : text;
}

//==============================================================================
/** The engine's plugin manager drops this function first when it goes, and with it the library, while
    everything that a search uses is still there. */
struct PluginLibrary::Lifetime
{
    std::shared_ptr<PluginLibrary> library;
    void operator()() const                 { library->stopScan(); }
};

PluginLibrary& PluginLibrary::of (te::Engine& engine)
{
    auto& stop = engine.getPluginManager().abortCurrentPluginScan;
    if (stop.target<Lifetime>() == nullptr) stop = Lifetime { std::make_shared<PluginLibrary> (engine) };
    return *stop.target<Lifetime>()->library;
}

PluginLibrary::PluginLibrary (te::Engine& e) : engine (e)
{
    auto& manager = engine.getPluginManager();
    manager.pluginFormatManager.addFormat (std::make_unique<clap::ClapFormat>());
    for (auto* format : manager.pluginFormatManager.getFormats()) readLv2Kinds (*format);
    manager.createPluginInstance = [this] (const juce::PluginDescription& d, double rate, int block, juce::String& error) { return create (d, rate, block, error); };
    read();

    // What the program was loading when it ended without a word is to blame for that.
    for (auto& d : LoadGuard::takeCulprits (engine)) refuse (d);
}

PluginLibrary::~PluginLibrary()             { stopScan(); }

std::vector<PluginLibrary::Crashed> PluginLibrary::takeCrashed()
{
    std::vector<Crashed> list;
    for (auto& program : crashnote::take (LoadGuard::folderOf (engine)))
    {
        const juce::File file (crashnote::pluginOf (program));
        const auto name = file.getFileNameWithoutExtension();

        // Audio Units and LV2 go by an identifier instead of a file, so the name of the file has to do for those.
        const auto isFrom = [&] (const juce::PluginDescription& d)
        {
            return juce::File::isAbsolutePath (d.fileOrIdentifier) ? juce::File (d.fileOrIdentifier) == file : d.name.equalsIgnoreCase (name);
        };

        // One that crashed while a song loaded it is refused already.
        if (std::ranges::any_of (refused, [&] (auto& r) { return isFrom (r.second.plugin); })) continue;
        Crashed crashed { name, {} };
        for (auto& d : inEveryFormat()) if (isFrom (d)) crashed.plugins.push_back (d);
        if (crashed.plugins.size() == 1) crashed.name = crashed.plugins.front().name;
        list.push_back (std::move (crashed));
    }
    return list;
}

//==============================================================================
std::vector<juce::PluginDescription> PluginLibrary::inEveryFormat() const
{
    std::vector<juce::PluginDescription> list;
    for (auto& d : engine.getPluginManager().knownPluginList.getTypes()) list.push_back (d);
    const auto key = [] (const juce::PluginDescription& d) { return std::tuple (d.name.toLowerCase(), d.manufacturerName.toLowerCase(), d.isInstrument, preferenceOf (d.pluginFormatName), d.fileOrIdentifier); };
    std::sort (list.begin(), list.end(), [&] (auto& a, auto& b) { return key (a) < key (b); });
    return list;
}

std::vector<juce::PluginDescription> PluginLibrary::installed() const
{
    auto list = inEveryFormat();
    const auto isSame = [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
    {
        return a.name.equalsIgnoreCase (b.name) && a.manufacturerName.equalsIgnoreCase (b.manufacturerName) && a.isInstrument == b.isInstrument;
    };

    list.erase (std::unique (list.begin(), list.end(), isSame), list.end());
    return list;
}

std::vector<PluginLibrary::Group> PluginLibrary::byMaker() const
{
    std::vector<Group> groups;

    for (auto& d : installed())
    {
        const auto maker = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Unknown maker");
        auto place = std::find_if (groups.begin(), groups.end(), [&] (auto& g) { return g.name.equalsIgnoreCase (maker); });
        if (place == groups.end()) place = groups.insert (groups.end(), Group { maker, {} });
        place->plugins.push_back (d);
    }

    std::sort (groups.begin(), groups.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
    return groups;
}

std::vector<PluginLibrary::Group> PluginLibrary::byKind() const
{
    const auto all = installed();
    std::vector<Group> groups;

    for (auto kind : allPluginKinds())
    {
        Group group { nameOf (kind), {} };
        std::copy_if (all.begin(), all.end(), std::back_inserter (group.plugins), [&] (auto& d) { return kindOf (d) == kind; });
        if (! group.plugins.empty()) groups.push_back (std::move (group));
    }

    return groups;
}

Result<juce::PluginDescription> PluginLibrary::find (std::string_view name) const
{
    auto wanted = juce::String (juce::CharPointer_UTF8 (std::string (name).c_str())).trim();
    auto list = installed();

    // "(CLAP)" or "clap" at the end asks for that format.
    for (auto& format : formatNames())
        if (const auto last = wanted.fromLastOccurrenceOf (" ", false, false).trimCharactersAtStart ("(").trimCharactersAtEnd (")"); last.equalsIgnoreCase (format))
        {
            auto all = inEveryFormat();
            std::erase_if (all, [&] (auto& d) { return d.pluginFormatName != format; });
            if (all.empty()) break;
            wanted = wanted.upToLastOccurrenceOf (" ", false, false).trim();
            list = std::move (all);
            break;
        }

    for (auto& d : inEveryFormat()) if (d.createIdentifierString() == wanted) return d;
    std::vector<juce::PluginDescription> exact, partial;

    for (auto& d : list)
    {
        if (fullName (d).equalsIgnoreCase (wanted)) return d;
        if (d.name.equalsIgnoreCase (wanted)) exact.push_back (d);
        else if (wanted.isNotEmpty() && fullName (d).containsIgnoreCase (wanted)) partial.push_back (d);
    }

    const auto& found = exact.empty() ? partial : exact;
    if (found.size() == 1) return found.front();

    if (found.empty())
    {
        for (auto& b : blocked())
            if (b.name.equalsIgnoreCase (wanted)) return Error { "'" + b.name.toStdString() + "' is blocked: it " + b.explanation() + ". plugin.retry('" + b.name.toStdString() + "') tries it again" };
        return Error { "there is no plugin '" + std::string (name) + "' installed" };
    }

    juce::StringArray names;
    for (auto& d : found) names.add (exact.empty() ? d.name : fullName (d));
    return Error { "'" + std::string (name) + "' could be " + listNames (names) };
}

//==============================================================================
std::vector<Blocked> PluginLibrary::blocked() const
{
    const std::scoped_lock hold (mutex);
    std::vector<Blocked> list;
    for (auto& [key, f] : files)
        if (f.problem) list.push_back ({ nameOfFile (f.file), f.file, f.format, *f.problem, f.when, f.detail });
    for (auto& [id, r] : refused) list.push_back ({ r.plugin.name, r.plugin.fileOrIdentifier, r.plugin.pluginFormatName, Blocked::Reason::crashedHere, r.since });
    std::sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return list;
}

std::optional<Blocked> PluginLibrary::findBlocked (const juce::String& file) const
{
    for (auto& b : blocked()) if (b.file == file) return b;
    return {};
}

Result<Blocked> PluginLibrary::matchBlocked (std::string_view name) const
{
    const juce::String wanted (juce::CharPointer_UTF8 (std::string (name).c_str()));
    std::vector<Blocked> found;

    for (auto& b : blocked())
    {
        if (b.name.equalsIgnoreCase (wanted) || b.file == wanted) { found = { b }; break; }
        if (b.name.containsIgnoreCase (wanted)) found.push_back (b);
    }

    if (found.empty()) return Error { "no blocked plugin is called '" + std::string (name) + "'" };
    if (found.size() > 1)
    {
        juce::StringArray names;
        for (auto& b : found) names.add (b.name);
        return Error { "'" + std::string (name) + "' could be " + listNames (names) };
    }

    return found.front();
}

Result<Blocked> PluginLibrary::unblock (std::string_view name)
{
    const auto found = matchBlocked (name);
    if (! found) return found;
    const auto& b = *found;
    std::vector<juce::PluginDescription> back;

    change ([&]
    {
        const std::scoped_lock hold (mutex);
        if (b.reason != Blocked::Reason::crashedHere) files.erase (b.format + ":" + b.file);
        else for (auto& [id, r] : refused) if (r.plugin.fileOrIdentifier == b.file && r.plugin.name == b.name) back.push_back (r.plugin);
        for (auto& d : back) refused.erase (d.createIdentifierString());
    });

    for (auto& d : back) engine.getPluginManager().knownPluginList.addType (d);
    reviveMissing (true);
    sendChangeMessage();
    return b;
}

void PluginLibrary::refuse (const juce::PluginDescription& d)
{
    change ([&]
    {
        const std::scoped_lock hold (mutex);
        refused[d.createIdentifierString()] = { d, stampOf (d.fileOrIdentifier), juce::Time::getCurrentTime() };
    });

    engine.getPluginManager().knownPluginList.removeType (d);
    sendChangeMessage();
}

//==============================================================================
void PluginLibrary::setUserFolders (const juce::FileSearchPath& paths)
{
    auto& known = engine.getPluginManager().knownPluginList;

    change ([&]
    {
        const auto before = std::exchange (folders, paths);
        folders.removeRedundantPaths();

        // What is in a folder that isn't searched any more goes with it. The next search finds what is in others as well.
        const std::scoped_lock hold (mutex);
        std::erase_if (files, [&] (auto& each)
        {
            const auto& f = each.second;
            const auto isIn = [&] (const juce::FileSearchPath& path) { return juce::File::isAbsolutePath (f.file) && path.isFileInPath (juce::File (f.file), true); };
            if (! isIn (before) || isIn (folders)) return false;
            for (auto& d : known.getTypes()) if (f.plugins.contains (d.createIdentifierString())) known.removeType (d);
            return true;
        });
    });

    sendChangeMessage();
}

void PluginLibrary::forgetAll()
{
    stopScan();
    change ([&]
    {
        const std::scoped_lock hold (mutex);
        files.clear();
        refused.clear();
        folders = juce::FileSearchPath();
    });

    result = {};
    engine.getPluginManager().knownPluginList.clear();
    sendChangeMessage();
}

//==============================================================================
std::unique_ptr<juce::AudioPluginInstance> PluginLibrary::create (const juce::PluginDescription& d, double sampleRate, int blockSize, juce::String& error)
{
    auto& formats = engine.getPluginManager().pluginFormatManager;

    // An LV2 plugin is known by its name only, and found if its bundle was read before.
    if (d.pluginFormatName == "LV2")
        for (auto* format : formats.getFormats())
            if (format->getName() == d.pluginFormatName && ! format->doesPluginStillExist (d))
            {
                juce::StringArray bundles;
                {
                    const std::scoped_lock hold (mutex);
                    for (auto& [key, f] : files) if (f.plugins.contains (d.createIdentifierString())) bundles.add (f.file);
                }

                juce::OwnedArray<juce::PluginDescription> unused;
                for (auto& bundle : bundles) format->findAllTypesForFile (unused, bundle);
            }

    auto made = formats.createPluginInstance (d, sampleRate, blockSize, error);
    // JUCE only says that it couldn't.
    if (made == nullptr && d.pluginFormatName == "VST3")
        for (auto* format : formats.getFormats())
            if (format->getName() == d.pluginFormatName) error = whyNothingIn (*format, d.fileOrIdentifier);

    if (made == nullptr || d.pluginFormatName != "LV2") return made;

    // If a plugin describes its channels wrongly, JUCE leaves some of them unconnected, and it crashes with the first block.
    const auto count = [&] (bool isInput)
    {
        int channels = 0;
        for (int i = 0; i < made->getBusCount (isInput); ++i) channels += made->getBus (isInput, i)->getLastEnabledLayout().size();
        return channels;
    };

    if (count (true) >= d.numInputChannels && count (false) >= d.numOutputChannels) return made;
    error = d.name + " describes its channels wrongly, and would crash";
    return {};
}

/** Plugins that weren't there when their project was opened, and are now. Those that were there and could not be
    loaded are only tried again when somebody asks for it. */
void PluginLibrary::reviveMissing (bool alsoFailed)
{
    for (auto* edit : engine.getActiveEdits().getEdits())
        if (edit->shouldLoadPlugins())
            for (auto* plugin : te::getAllPlugins (*edit, false))
            {
                auto* external = dynamic_cast<te::ExternalPlugin*> (plugin);
                if (external == nullptr || ! external->isMissing() || external->findMatchingPlugin() == nullptr) continue;
                if (! alsoFailed && external->getLoadError().isNotEmpty() && ! result.added.contains (external->desc.name)) continue;

                // Loading one stops playback, and would end a recording.
                if (edit->getTransport().isPlaying() || edit->getTransport().isRecording())
                {
                    juce::Timer::callAfterDelay (1000, [this, alsoFailed, alive = std::weak_ptr<bool> (isAlive)] { if (alive.lock() != nullptr) reviveMissing (alsoFailed); });
                    break;
                }

                external->forceFullReinitialise();
            }
}
}
