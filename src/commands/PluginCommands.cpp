#include "PluginCommands.h"
#include "Registry.h"
#include "Values.h"
#include "base/Text.h"
#include "library/SoundKinds.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginParameters.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t longestList = 40;

const te::ExternalPlugin* pluginAt (const Project& p, Ref ref)  { return dynamic_cast<const te::ExternalPlugin*> (p.device (ref.number)); }

/** Scripts are checked on a copy of the project, which doesn't load plugins. */
bool isCopyForChecking (const te::ExternalPlugin& plugin)       { return ! plugin.edit.shouldLoadPlugins(); }

std::string quote (const juce::String& name)            { return quoteText (name.toStdString()); }
std::string more (std::size_t total)    { return total > longestList ? "\n... " + std::to_string (total - longestList) + " more; use more words" : ""; }
}

std::string whyNotLoaded (const te::ExternalPlugin& plugin)
{
    const auto reason = const_cast<te::ExternalPlugin&> (plugin).getLoadError().toStdString();
    return plugin.getName().toStdString() + " isn't loaded" + (reason.empty() ? "; it may not be installed" : ": " + reason);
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

    if (plugin.getAudioPluginInstance() == nullptr) return Error { whyNotLoaded (plugin) };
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
    if (plugin.getAudioPluginInstance() == nullptr) return " (" + whyNotLoaded (plugin) + ". Its settings are kept)";
    return " by " + quoteUnlessWord (plugin.desc.manufacturerName.toStdString()) + ", " + std::to_string (plugin.getNumAutomatableParameters())
             + " parameters; search them with d1.params('cutoff')";
}

std::string listPluginParameters (const te::ExternalPlugin& plugin, std::string_view words)
{
    if (plugin.getAudioPluginInstance() == nullptr) return whyNotLoaded (plugin);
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

    for (auto& d : plugins::installed (engine))
    {
        library::SoundEntry e;
        e.type = library::SoundEntry::Type::plugin;
        e.id = d.createIdentifierString().toStdString();
        e.name = e.track = d.name.toStdString();
        e.kind = d.isInstrument ? "synth" : library::effectKind;
        e.words = { d.manufacturerName.toStdString() };
        e.canHear = false;
        e.whyNot = "a plugin is heard once a track plays it";
        sounds.push_back (std::move (e));
    }

    return sounds;
}

std::string listInstalledPlugins (te::Engine& engine, std::string_view words)
{
    const juce::String wanted (juce::CharPointer_UTF8 (std::string (words).c_str()));
    std::string text;
    std::size_t count = 0;

    for (auto& d : plugins::installed (engine))
        if ((d.manufacturerName + " " + d.name).containsIgnoreCase (wanted) && ++count <= longestList)
            text += (text.empty() ? "" : "\n") + quote (d.name) + (d.isInstrument ? " (instrument)" : "") + " by " + quoteUnlessWord (d.manufacturerName.toStdString());

    return count == 0 ? "no installed plugin matches" : text + more (count);
}
}
