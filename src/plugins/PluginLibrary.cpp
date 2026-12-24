#include "PluginLibrary.h"
#include "LoadGuard.h"
#include "PluginFormats.h"
#include "clap/ClapFormat.h"
#include "scan/ScanProcess.h"

namespace daw::plugins
{
namespace
{
constexpr const char* settingName = "pluginLibrary";

juce::String fullName (const juce::PluginDescription& d)    { return d.manufacturerName + " " + d.name; }

/** "a, b and 3 more". */
std::string listNames (const juce::StringArray& names)
{
    constexpr int most = 8;
    return juce::StringArray (names.begin(), juce::jmin (most, names.size())).joinIntoString (", ").toStdString()
             + (names.size() > most ? " and " + std::to_string (names.size() - most) + " more" : "");
}

const juce::StringArray& reasonIds()
{
    static const juce::StringArray ids { "crashed", "hung", "unusable", "crashedHere" };
    return ids;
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
        case Reason::unusable:      return "could not be loaded; it may be damaged or made for another system";
        case Reason::crashedHere:   return "crashed this program while it was loaded";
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
    load();

    // What the program was loading when it ended without a word is to blame for that.
    for (auto& d : LoadGuard::takeCulprits (engine)) refuse (d);
}

PluginLibrary::~PluginLibrary()             { stopScan(); }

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
        if (f.problem) list.push_back ({ nameOfFile (f.file), f.file, f.format, *f.problem, f.when });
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

    {
        const std::scoped_lock hold (mutex);
        if (b.reason != Blocked::Reason::crashedHere) files.erase (b.format + ":" + b.file);
        else for (auto& [id, r] : refused) if (r.plugin.fileOrIdentifier == b.file && r.plugin.name == b.name) back.push_back (r.plugin);
        for (auto& d : back) refused.erase (d.createIdentifierString());
    }

    for (auto& d : back) engine.getPluginManager().knownPluginList.addType (d);
    save();
    reviveMissing();
    sendChangeMessage();
    return b;
}

void PluginLibrary::refuse (const juce::PluginDescription& d)
{
    { const std::scoped_lock hold (mutex); refused[d.createIdentifierString()] = { d, stampOf (d.fileOrIdentifier), juce::Time::getCurrentTime() }; }
    engine.getPluginManager().knownPluginList.removeType (d);
    save();
    sendChangeMessage();
}

//==============================================================================
void PluginLibrary::setFavorite (const juce::String& id, bool isWanted)
{
    if (isWanted) favorites.insert (id); else favorites.erase (id);
    save();
    sendChangeMessage();
}

void PluginLibrary::setUserFolders (const juce::FileSearchPath& paths)
{
    folders = paths;
    folders.removeRedundantPaths();
    save();
    sendChangeMessage();
}

void PluginLibrary::forgetAll()
{
    stopScan();
    { const std::scoped_lock hold (mutex); files.clear(); refused.clear(); }
    favorites.clear();
    folders = juce::FileSearchPath();
    result = {};
    engine.getPluginManager().knownPluginList.clear();
    save();
    sendChangeMessage();
}

//==============================================================================
void PluginLibrary::load()
{
    const auto xml = engine.getPropertyStorage().getPropertiesFile().getXmlValue (settingName);
    if (xml == nullptr) return;

    for (auto* e : xml->getChildIterator())
    {
        if (e->hasTagName ("FAVORITE")) favorites.insert (e->getStringAttribute ("id"));
        else if (e->hasTagName ("FOLDER")) folders.add (juce::File (e->getStringAttribute ("path")));
        else if (e->hasTagName ("REFUSED"))
        {
            Refused r { {}, e->getStringAttribute ("stamp").getLargeIntValue(), juce::Time (e->getStringAttribute ("when").getLargeIntValue()) };
            if (const auto* d = e->getFirstChildElement(); d != nullptr && r.plugin.loadFromXml (*d)) refused[r.plugin.createIdentifierString()] = r;
        }
        else if (e->hasTagName ("FILE"))
        {
            Examined f { e->getStringAttribute ("path"), e->getStringAttribute ("format"), e->getStringAttribute ("stamp").getLargeIntValue(), {},
                         juce::Time (e->getStringAttribute ("when").getLargeIntValue()), juce::StringArray::fromLines (e->getStringAttribute ("plugins")) };
            if (const int reason = reasonIds().indexOf (e->getStringAttribute ("problem")); reason >= 0) f.problem = (Blocked::Reason) reason;
            f.plugins.removeEmptyStrings();
            files[keyOf (f)] = f;
        }
    }
}

void PluginLibrary::save() const
{
    juce::XmlElement xml ("PLUGINS");
    for (auto& id : favorites) xml.createNewChildElement ("FAVORITE")->setAttribute ("id", id);
    for (int i = 0; i < folders.getNumPaths(); ++i) xml.createNewChildElement ("FOLDER")->setAttribute ("path", folders[i].getFullPathName());

    {
        const std::scoped_lock hold (mutex);
        for (auto& [key, f] : files)
        {
            auto* e = xml.createNewChildElement ("FILE");
            e->setAttribute ("path", f.file);
            e->setAttribute ("format", f.format);
            e->setAttribute ("stamp", juce::String (f.stamp));
            e->setAttribute ("when", juce::String (f.when.toMilliseconds()));
            if (f.problem) e->setAttribute ("problem", reasonIds()[(int) *f.problem]);
            if (! f.plugins.isEmpty()) e->setAttribute ("plugins", f.plugins.joinIntoString ("\n"));
        }

        for (auto& [id, r] : refused)
        {
            auto* e = xml.createNewChildElement ("REFUSED");
            e->setAttribute ("stamp", juce::String (r.stamp));
            e->setAttribute ("when", juce::String (r.since.toMilliseconds()));
            e->addChildElement (r.plugin.createXml().release());
        }
    }

    engine.getPropertyStorage().getPropertiesFile().setValue (settingName, &xml);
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
    if (d.pluginFormatName == "LV2") keepLv2CodeLoaded();
    return made;
}

/** Plugins that weren't there when their project was opened, and are now. */
void PluginLibrary::reviveMissing()
{
    for (auto* edit : engine.getActiveEdits().getEdits())
        if (edit->shouldLoadPlugins())
            for (auto* plugin : te::getAllPlugins (*edit, false))
                if (auto* external = dynamic_cast<te::ExternalPlugin*> (plugin); external != nullptr && external->isMissing() && external->findMatchingPlugin() != nullptr)
                    external->forceFullReinitialise();
}
}
