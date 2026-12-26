#include "PluginCommands.h"
#include "Registry.h"
#include "Routing.h"
#include "TrackCommands.h"
#include "Values.h"
#include "base/Text.h"
#include "library/SoundKinds.h"
#include "model/PluginOutput.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginParameters.h"
#include "plugins/PluginPresets.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t longestList = 40;

const te::ExternalPlugin* pluginAt (const Project& p, Ref ref)  { return dynamic_cast<const te::ExternalPlugin*> (p.device (ref.number)); }

/** Scripts are checked on a copy of the project, which doesn't load plugins. */
bool isCopyForChecking (const te::ExternalPlugin& plugin)       { return ! plugin.edit.shouldLoadPlugins(); }

/** Gives a plugin settings that it saved before. */
class SettingsChange final : public juce::UndoableAction
{
public:
    SettingsChange (const te::ExternalPlugin& p, juce::MemoryBlock b, juce::MemoryBlock a) : edit (p.edit), owner (p.itemID), before (std::move (b)), after (std::move (a)) {}

    bool perform() override             { return ! std::exchange (hasHappened, false) ? apply (after) : true; }
    bool undo() override                { return apply (before); }
    int getSizeInUnits() override       { return 1; }

private:
    te::Edit& edit;
    te::EditItemID owner;               // looked up each time: undoing a delete makes a new plugin object
    juce::MemoryBlock before, after;
    bool hasHappened = true;

    bool apply (const juce::MemoryBlock& settings)
    {
        const auto plugin = edit.getPluginCache().getPluginFor (owner);
        auto* external = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (external == nullptr) return false;

        // A plugin that is missing takes them once it is back.
        external->deliverNewValues();           // or what was set before would come after
        external->state.setProperty (te::IDs::state, settings.toBase64Encoding(), nullptr);
        external->setSettings (settings);
        plugins::takeValues (*external);
        return true;
    }
};

std::string quote (const juce::String& name)            { return quoteText (name.toStdString()); }

/** The search hasn't found it, or its file went away after that. */
bool isGone (const te::ExternalPlugin& plugin)
{
    const auto known = plugin.engine.getPluginManager().knownPluginList.getTypes();
    const auto& where = plugin.desc.fileOrIdentifier;
    return std::none_of (known.begin(), known.end(), [&] (auto& d) { return d.fileOrIdentifier == where; })
        || (juce::File::isAbsolutePath (where) && ! juce::File (where).exists());
}

std::optional<plugins::Blocked> blockOf (const te::ExternalPlugin& plugin)
{
    return plugins::PluginLibrary::of (plugin.engine).findBlocked (plugin.desc.fileOrIdentifier);
}

/** With the command that helps. */
std::string whyAndWhatHelps (const te::ExternalPlugin& plugin)
{
    const auto blocked = blockOf (plugin);
    return whyNotLoaded (plugin) + (blocked ? ". plugin.retry('" + blocked->name.toStdString() + "') tries it again" : "");
}

std::string more (std::size_t total)    { return total > longestList ? "\n... " + std::to_string (total - longestList) + " more; use more words" : ""; }
}

std::string whyNotLoaded (const te::ExternalPlugin& plugin)
{
    if (const auto blocked = blockOf (plugin)) return plugin.getName().toStdString() + " isn't loaded, because it " + blocked->explanation();

    // What JUCE and the engine say about a plugin that is gone doesn't help anybody.
    auto reason = const_cast<te::ExternalPlugin&> (plugin).getLoadError().toStdString();
    if (isGone (plugin) || reason.starts_with ("ERROR!")) reason.clear();
    return plugin.getName().toStdString() + " isn't loaded" + (reason.empty() ? "; it may not be installed" : ": " + reason);
}

std::string whatIsNotLoaded (const Project& project)
{
    std::vector<const te::ExternalPlugin*> gone;
    for (auto* p : te::getAllPlugins (project.edit(), false))
        if (const auto* external = dynamic_cast<const te::ExternalPlugin*> (p); external != nullptr && external->getAudioPluginInstance() == nullptr && ! external->isInitialisingAsync()) gone.push_back (external);

    if (gone.empty()) return {};
    std::vector<std::string> names;
    for (auto* p : gone) if (const auto name = p->getName().toStdString(); std::ranges::count (names, name) == 0) names.push_back (name);
    if (names.size() == 1) return whyNotLoaded (*gone.front()) + ". Its settings are kept";

    std::string text = names.front();
    for (std::size_t i = 1; i < std::min<std::size_t> (names.size(), 3); ++i) text += (i + 1 == names.size() ? " and " : ", ") + names[i];
    if (names.size() > 3) text += " and " + std::to_string (names.size() - 3) + " more";
    return text + " aren't loaded; they may not be installed. Their settings are kept";
}

Result<PropertyInfo> findPluginProperty (const te::ExternalPlugin& plugin, std::string_view name)
{
    if (isCopyForChecking (plugin))
        return textProperty (Kind::device, std::string (name), "A plugin parameter",
                             [] (const Project&, Ref) { return std::string ("unknown"); },
                             [] (Transaction& t, Ref ref, const std::string&) -> Status
                             {
                                 t.notice (ref.toString() + ": plugin parameters can't be checked before they are set");
                                 return Ok {};
                             });

    if (plugin.getAudioPluginInstance() == nullptr) return Error { whyAndWhatHelps (plugin) };
    const auto* parameter = plugins::findParameter (plugin, name);

    if (parameter == nullptr)
    {
        std::vector<std::string> names;
        for (auto* p : plugin.getAutomatableParameters()) names.push_back (p->getParameterName().toStdString());
        const auto suggestion = suggest (name, names);
        return Error { plugin.getName().toStdString() + " has no parameter '" + std::string (name) + "'."
                         + (suggestion.empty() ? " Search with read(\"d1.params('cutoff')\")" : suggestion) };
    }

    const auto find = [id = parameter->paramID] (const Project& p, Ref ref) -> te::AutomatableParameter*
    {
        const auto* owner = pluginAt (p, ref);
        return owner != nullptr ? owner->getAutomatableParameterByID (id).get() : nullptr;
    };

    auto property = textProperty (Kind::device, parameter->getParameterName().toStdString(), "A plugin parameter",
        [find] (const Project& p, Ref ref)
        {
            const auto* target = find (p, ref);
            return target != nullptr ? plugins::displayedValue (*pluginAt (p, ref), *target) : std::string();
        },
        [find] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto* target = find (t.project, ref);
            if (target == nullptr) return Error { ref.toString() + " no longer has this parameter" };
            const auto position = plugins::positionFor (*pluginAt (t.project, ref), *target, text);
            if (! position) return position.error();
            setParameter (t, *target, *position);
            return Ok {};
        });

    const auto owner = [] (const te::AutomatableParameter& p) -> const te::ExternalPlugin& { return *dynamic_cast<const te::ExternalPlugin*> (p.getPlugin()); };
    property.automation = AutomationInfo { find,
        [owner] (const te::AutomatableParameter& p, float position)           { return plugins::displayedValue (owner (p), p, position); },
        [owner] (const te::AutomatableParameter& p, const std::string& text)  { return plugins::positionFor (owner (p), p, text); } };
    return property;
}

std::string describePlugin (const te::ExternalPlugin& plugin)
{
    if (plugin.getAudioPluginInstance() == nullptr) return " (" + whyAndWhatHelps (plugin) + ". Its settings are kept)";
    std::string text = " by " + quoteUnlessWord (plugin.desc.manufacturerName.toStdString()) + ", " + std::to_string (plugin.getNumAutomatableParameters())
             + " parameters; search them with d1.params('cutoff')";

    if (const auto list = outputs::of (plugin); list.size() > 1)
    {
        const auto taken = outputs::takenFrom (plugin);
        text += " outputs=";
        for (std::size_t i = 0; i < list.size() && i < longestList; ++i)
        {
            text += (i == 0 ? "" : ", ") + std::to_string (i + 1) + " " + quoteUnlessWord (list[i].name);
            for (auto* output : taken) if (output->bus() == (int) i) text += " on " + Ref { Kind::track, Project::numberOf (output->getOwnerTrack()->state) }.toString();
        }
    }

    return text;
}

std::string listPluginParameters (const te::ExternalPlugin& plugin, std::string_view words)
{
    if (plugin.getAudioPluginInstance() == nullptr) return whyAndWhatHelps (plugin);
    const auto found = plugins::searchParameters (plugin, words);
    if (found.empty()) return "no parameter has '" + std::string (words) + "' in its name";
    std::string text;

    for (std::size_t i = 0; i < std::min (found.size(), longestList); ++i)
        text += (i == 0 ? "" : "\n") + quote (found[i]->getParameterName()) + "=" + quoteUnlessWord (plugins::displayedValue (plugin, *found[i]));

    return text + more (found.size());
}

std::vector<library::SoundEntry> pluginSounds (te::Engine& engine)
{
    std::vector<library::SoundEntry> sounds;

    for (auto& d : plugins::PluginLibrary::of (engine).installed())
    {
        library::SoundEntry e;
        e.type = library::SoundEntry::Type::plugin;
        e.id = d.createIdentifierString().toStdString();
        e.name = e.track = d.name.toStdString();
        e.kind = d.isInstrument ? "synth" : library::effectKind;
        e.words = { d.manufacturerName.toStdString() };
        if (const auto kind = plugins::kindOf (d); kind != plugins::PluginKind::instrument && kind != plugins::PluginKind::other) e.words.push_back (plugins::nameOf (kind).toLowerCase().toStdString());
        e.canHear = false;
        e.whyNot = "a plugin is heard once a track plays it";
        sounds.push_back (std::move (e));
    }

    return sounds;
}

void recordPluginSettings (Transaction& t, Ref device, juce::MemoryBlock before, juce::MemoryBlock after)
{
    if (const auto* plugin = pluginAt (t.project, device))
        t.project.undo().perform (new SettingsChange (*plugin, std::move (before), std::move (after)));
}

//==============================================================================
namespace
{
/** Which output is meant by "Snare" or "3", counted from 0. */
Result<int> findOutput (const te::ExternalPlugin& plugin, const std::string& text)
{
    const auto list = outputs::of (plugin);
    const juce::String wanted (juce::CharPointer_UTF8 (text.c_str()));
    std::vector<int> found;
    std::vector<std::string> names;

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const juce::String name (juce::CharPointer_UTF8 (list[(std::size_t) i].name.c_str()));
        names.push_back (list[(std::size_t) i].name);
        if (name.equalsIgnoreCase (wanted)) return i;
        if (name.containsIgnoreCase (wanted)) found.push_back (i);
    }

    if (wanted.containsOnly ("0123456789") && wanted.isNotEmpty())
    {
        const int number = wanted.getIntValue();
        if (number >= 1 && number <= (int) list.size()) return number - 1;
        return Error { plugin.getName().toStdString() + " has outputs 1 to " + std::to_string (list.size()) };
    }

    if (found.size() == 1) return found.front();
    return Error { plugin.getName().toStdString() + " has no output '" + text + "'." + suggest (text, names) };
}

/** Makes a track play an output, in place of what it played before. */
Status playOutput (Transaction& t, te::Track& track, const te::ExternalPlugin* plugin, int bus)
{
    if (auto* old = outputs::playedBy (track)) old->deleteFromParent();
    if (plugin == nullptr) return Ok {};
    if (bus == 0) return Error { "the first output is heard on the plugin's own track" };
    const auto made = t.project.edit().getPluginCache().createNewPlugin (PluginOutput::createState (Project::numberOf (plugin->state), bus));
    track.pluginList.insertPlugin (made, 0, nullptr);
    return checkForLoops (t.project);
}
}

Result<TrackRef> DeviceOutput::run (Transaction& t, const Args& a)
{
    const auto* plugin = pluginAt (t.project, a.device);
    const Ref ref (a.device);
    if (plugin == nullptr) return Error { ref.toString() + " is not a plugin" };
    if (isCopyForChecking (*plugin)) return a.on ? Result<TrackRef> (*a.on) : TrackAdd::run (t, { a.output, {}, {} });
    if (plugin->getAudioPluginInstance() == nullptr) return Error { whyAndWhatHelps (*plugin) };
    if (outputs::of (*plugin).size() < 2) return Error { plugin->getName().toStdString() + " has only one output" };
    const auto bus = findOutput (*plugin, a.output);
    if (! bus) return bus.error();

    auto track = a.on;
    if (! track)
    {
        const auto home = channelOf (t.project, *plugin);
        if (home.kind != Kind::track) return Error { ref.toString() + " is on the master, which every track plays into" };
        auto* parent = t.project.track (home.number)->getParentTrack();
        const auto made = TrackAdd::run (t, { outputs::of (*plugin)[(std::size_t) *bus].name, parent != nullptr ? std::optional (TrackRef { Project::numberOf (parent->state) }) : std::nullopt, TrackRef { home.number } });
        if (! made) return made.error();
        track = *made;
    }

    auto* target = dynamic_cast<te::AudioTrack*> (t.project.track (track->number));
    if (target == nullptr) return Error { Ref (*track).toString() + " is not a track with sound of its own" };
    if (auto status = playOutput (t, *target, plugin, *bus); ! status) return status.error();
    t.changed (*track, "output", {}, ref.toString() + ":" + std::to_string (*bus + 1));
    return *track;
}

Result<Ok> PluginPresetLoad::run (Transaction& t, const Args& a)
{
    const Ref ref (a.device);
    auto* plugin = dynamic_cast<te::ExternalPlugin*> (t.project.device (a.device.number));
    if (plugin == nullptr) return Error { ref.toString() + " is not a plugin; preset.load is for built-in devices" };
    if (isCopyForChecking (*plugin)) return Ok {};
    if (plugin->getAudioPluginInstance() == nullptr) return Error { whyAndWhatHelps (*plugin) };

    const auto preset = plugins::findPreset (*plugin, a.preset);
    if (! preset) return preset.error();
    auto before = plugin->getSettings();
    if (auto status = plugins::loadPreset (*plugin, *preset); ! status) return status.error();
    plugins::takeValues (*plugin);
    recordPluginSettings (t, ref, std::move (before), plugin->getSettings());
    t.changed (ref, "settings", {}, preset->name.toStdString());
    return Ok {};
}

Result<Ok> PluginPresetSave::run (Transaction& t, const Args& a)
{
    auto* plugin = dynamic_cast<te::ExternalPlugin*> (t.project.device (a.device.number));
    if (plugin == nullptr) return Error { Ref (a.device).toString() + " is not a plugin; preset.save is for built-in devices" };
    if (isCopyForChecking (*plugin)) return Ok {};
    t.whenDone ([plugin, name = juce::String (juce::CharPointer_UTF8 (a.name.c_str()))] { return plugins::savePreset (*plugin, name); });
    return Ok {};
}

std::string listPluginPresets (const te::ExternalPlugin& plugin, std::string_view words)
{
    const auto wanted = juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (std::string (words).c_str())), " ", {});
    std::string text;
    std::size_t count = 0;

    for (auto& p : plugins::presetsOf (plugin))
        if (std::all_of (wanted.begin(), wanted.end(), [&] (auto& w) { return p.name.containsIgnoreCase (w); }) && ++count <= longestList)
            text += (text.empty() ? "" : "\n") + quote (p.name) + (p.program >= 0 ? "" : " (file)");

    return count == 0 ? "none" : text + more (count);
}

void addPluginCommands (Registry& r)
{
    r.add<DeviceOutput>();
    r.add<PluginPresetLoad>();
    r.add<PluginPresetSave>();

    r.add (textProperty (Kind::track, "output", "Output of a plugin on another track that it plays, as in d1:2, or none. See device.output",
        [] (const Project& p, Ref ref) -> std::string
        {
            const auto* output = outputs::playedBy (*p.track (ref.number));
            return output != nullptr ? Ref { Kind::device, output->device() }.toString() + ":" + std::to_string (output->bus() + 1) : "none";
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& track = *t.project.track (ref.number);
            if (text == "none") return playOutput (t, track, nullptr, 0);
            const auto colon = text.find (':');
            const auto device = Ref::parse (text.substr (0, colon));
            if (! device || device->kind != Kind::device || colon == std::string::npos) return Error { "'" + text + "' is not an output; write d1:2 or none" };
            const auto done = DeviceOutput::run (t, { DeviceRef { device->number }, text.substr (colon + 1), TrackRef { ref.number } });
            if (! done) return done.error();
            return Ok {};
        }));
}
}
