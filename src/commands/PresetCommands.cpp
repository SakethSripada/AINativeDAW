#include "PresetCommands.h"
#include "base/Text.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "commands/Routing.h"
#include "library/Presets.h"
#include "library/PresetWords.h"
#include "notation/Pitch.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t longestList = 40, pageLength = 30;

Result<const devices::DevicePlugin*> builtInDevice (const Project& project, DeviceRef ref)
{
    const auto* plugin = project.device (ref.number);
    if (plugin == nullptr) return Error { "there is no " + Ref (ref).toString() };
    const auto* device = dynamic_cast<const devices::DevicePlugin*> (plugin);
    if (device == nullptr || device->type() == nullptr) return Error { "presets are only for built-in devices" };
    return device;
}

/** The settings a preset holds. Whether the device is switched on isn't one of them. */
std::vector<PropertyInfo> presetProperties (const te::Plugin& device)
{
    auto properties = parameterProperties (device);
    std::erase_if (properties, [] (auto& p) { return p.name == devices::bypassId; });
    return properties;
}

std::string defaultOf (const devices::DevicePlugin& device, const PropertyInfo& property)
{
    for (auto* p : device.parameters())
        if (p->info.id == property.name)
            return property.choices.empty() ? printNumber (p->info.defaultValue, property.unit)
                                            : property.choices[(std::size_t) p->info.defaultValue];

    return {};
}

/** What a device's preset sets, on a device that may already have other settings. */
Status apply (Transaction& t, DeviceRef ref, const presets::Settings& settings, const std::string& presetName)
{
    const auto device = builtInDevice (t.project, ref);
    if (! device) return device.error();
    const auto properties = presetProperties (**device);
    std::map<std::string, std::string> wanted;

    // What a preset doesn't mention goes back to its default, except for the sample.
    for (auto& p : properties)
        if (p.name != "sample") wanted[p.name] = defaultOf (**device, p);

    for (auto& [name, value] : settings) wanted[name] = value;

    for (auto& p : properties)
        if (const auto value = wanted.find (p.name); value != wanted.end())
        {
            if (auto status = setProperty (t, ref, p, value->second); ! status)
                return Error { "the preset '" + presetName + "' has a wrong " + p.name + ": " + status.error().message };

            wanted.erase (value);
        }

    if (! wanted.empty()) t.notice ("the preset has settings this version doesn't know, such as " + wanted.begin()->first);
    return Ok {};
}

/** The devices right behind this one that came with it in a chain. One that was moved away, or
    that something else now stands in front of, isn't part of it any more. */
std::vector<te::Plugin*> restOfChain (const Project& project, const te::Plugin& first)
{
    const auto chain = first.state[ids::presetChain];
    std::vector<te::Plugin*> rest;
    if (chain.isVoid()) return rest;

    const auto devices = project.devicesOn (channelOf (project, first));
    auto next = std::find (devices.begin(), devices.end(), &first);
    while (next != devices.end() && ++next != devices.end() && (*next)->state[ids::presetChain] == chain && (*next)->state[ids::presetControls].isVoid())
        rest.push_back (*next);
    return rest;
}

DeviceRef refOf (const te::Plugin& device)      { return { Project::numberOf (device.state) }; }

/** The part of a chain that isn't in the devices themselves. */
juce::String controlsOf (presets::Preset p)
{
    p.settings.clear();
    for (auto& d : p.following) d.settings.clear();
    return juce::String::fromUTF8 (p.toString().c_str());
}

/** Puts back the macros and modulators that these devices were loaded with, if they still are the same devices. */
void restoreControls (Transaction& t, const te::Plugin& first, presets::Preset& preset)
{
    const auto text = first.state[ids::presetControls].toString();
    if (text.isEmpty()) return;
    auto loaded = presets::parse (preset.name, text);
    if (! loaded || (loaded->macros.empty() && loaded->modulators.empty())) return;

    if (loaded->deviceNames() != preset.deviceNames())
        return t.notice ("the preset's macros and modulators were left out, as its devices have changed");

    preset.macros = std::move (loaded->macros);
    preset.modulators = std::move (loaded->modulators);
}
}

Result<Ok> PresetLoad::run (Transaction& t, const Args& a)
{
    const auto found = builtInDevice (t.project, a.device);
    if (! found) return found.error();
    const te::Plugin::Ptr first (t.project.device (a.device.number));
    const auto preset = presets::find (a.preset, (*found)->type()->id);
    if (! preset) return preset.error();

    for (auto* old : restOfChain (t.project, *first))
    {
        t.removed (refOf (*old));
        old->deleteFromParent();
    }

    if (auto status = apply (t, a.device, preset->settings, preset->name); ! status) return status;

    const bool hasControls = ! preset->macros.empty() || ! preset->modulators.empty();
    auto& undo = t.project.undo();
    if (preset->isChain() || hasControls)
    {
        first->state.setProperty (ids::presetChain, a.device.number, &undo);
        first->state.setProperty (ids::presetControls, controlsOf (*preset), &undo);
    }
    else
    {
        first->state.removeProperty (ids::presetChain, &undo);
        first->state.removeProperty (ids::presetControls, &undo);
    }

    const auto channel = channelOf (t.project, *first);
    auto* list = t.project.deviceListOf (channel);
    int place = list->indexOf (first.get()) + 1;

    for (auto& next : preset->following)
    {
        const te::Plugin::Ptr device = t.project.edit().getPluginCache().createNewPlugin (devices::DevicePlugin::createState (next.type));
        if (device == nullptr) return Error { "the device could not be created" };
        if (device->isSynth()) return Error { "the preset '" + preset->name + "' has an instrument behind another device" };
        if (auto status = insertDevice (t, *device, channel, place++); ! status) return status;
        const auto ref = t.project.assignRef (device->state, Kind::device);
        t.added (ref);
        device->state.setProperty (ids::presetChain, a.device.number, &undo);
        if (auto status = apply (t, { ref.number }, next.settings, preset->name); ! status) return status;
    }

    if (hasControls) t.notice ("the preset's macros and modulators are kept but not connected yet");
    return Ok {};
}

Result<Ok> PresetSave::run (Transaction& t, const Args& a)
{
    std::vector<const devices::DevicePlugin*> chain;

    for (auto ref : a.devices)
    {
        const auto device = builtInDevice (t.project, ref);
        if (! device) return device.error();
        if (std::find (chain.begin(), chain.end(), *device) != chain.end()) return Error { Ref (ref).toString() + " is there twice" };
        if (! chain.empty() && channelOf (t.project, **device) != channelOf (t.project, *chain.front()))
            return Error { "the devices of a preset have to be on one track" };
        chain.push_back (*device);
    }

    if (chain.size() == 1)
        for (auto* next : restOfChain (t.project, *chain.front())) chain.push_back (dynamic_cast<const devices::DevicePlugin*> (next));

    const auto order = t.project.devicesOn (channelOf (t.project, *chain.front()));
    const auto place = [&] (const te::Plugin* p) { return std::find (order.begin(), order.end(), p); };
    std::sort (chain.begin(), chain.end(), [&] (auto* x, auto* y) { return place (x) < place (y); });

    // Everything becomes a line of a text file.
    const auto line = [] (const std::string& text) { return juce::String::fromUTF8 (text.c_str()).replaceCharacters ("\r\n,", "   ").trim(); };
    const auto words = [&] (const std::string& text)
    {
        std::vector<std::string> list;
        for (auto& w : juce::StringArray::fromTokens (line (text), false)) if (w.isNotEmpty()) list.push_back (w.toLowerCase().toStdString());
        return list;
    };

    presets::Preset preset;
    preset.name = a.name;
    preset.device = chain.front()->type()->id;
    preset.tags = line (a.tags).toStdString();
    preset.category = juce::StringArray::fromTokens (line (a.category).toLowerCase(), false).joinIntoString (" ").toStdString();
    preset.characters = words (a.character);
    preset.genres = words (a.genres);
    if (auto status = presets::checkWords (preset); ! status) return status;

    if (! a.note.empty())
    {
        preset.note = line (a.note).toStdString();
        if (! notation::parsePitch (preset.note)) return Error { "'" + a.note + "' is not a note; write F1 or C#4" };
    }

    for (auto* device : chain)
    {
        const auto ref = refOf (*device);
        presets::Settings settings;
        for (auto& p : presetProperties (*device))
            if (const auto value = p.get (t.project, ref); value != defaultOf (*device, p) && ! (p.name == "sample" && value == "none"))
                settings.emplace_back (p.name, value);

        if (device == chain.front()) preset.settings = std::move (settings);
        else                         preset.following.push_back ({ std::string (device->type()->id), std::move (settings) });
    }

    restoreControls (t, *chain.front(), preset);

    // An agent may add presets, but not replace the user's.
    const bool mayReplace = ! t.mayUseFile;
    if (auto status = presets::checkCanSave (preset, mayReplace); ! status) return status;
    t.whenDone ([=] { return presets::save (preset, mayReplace); });
    t.notice ("saved the preset '" + preset.name + "'" + (chain.size() > 1 ? " with " + std::to_string (chain.size()) + " devices" : ""));
    return Ok {};
}

std::string listPresets (std::string_view query)
{
    std::string words;
    std::size_t page = 1;

    // The quotes are the ones of presets('bell', page=2).
    for (auto& part : juce::StringArray::fromTokens (juce::String::fromUTF8 (query.data(), (int) query.size()), " ,'\"", {}))
    {
        if (part.startsWith ("page=")) page = (std::size_t) juce::jlimit (1, 1000, part.substring (5).getIntValue());
        else if (part.isNotEmpty()) words += (words.empty() ? "" : " ") + part.toStdString();
    }

    const auto found = presets::search (words);
    if (found.empty()) return "no preset has these words";
    const auto numPages = (found.size() + pageLength - 1) / pageLength;
    page = std::min (page, numPages);
    std::string text;

    const auto add = [&text] (const std::string& part, const char* before) { if (! part.empty()) text += before + part; };
    const auto list = [] (const std::vector<std::string>& items) { std::string all; for (auto& i : items) all += (all.empty() ? "" : " ") + i; return all; };

    for (auto i = (page - 1) * pageLength; i < std::min (found.size(), page * pageLength); ++i)
    {
        auto& p = found[i];
        text += (text.empty() ? "" : "\n") + quoteText (p.name) + " " + p.device;
        for (auto& d : p.following) text += "+" + d.type;
        if (! p.isFactory) text += " (user's)";

        // Some of it was written by others, so it is shown as one quoted text.
        auto described = p.category;
        for (auto& more : { list (p.characters), list (p.genres), p.tags })
            if (! more.empty()) described += (described.empty() ? "" : ", ") + more;
        add (described.empty() ? "" : quoteUnlessWord (described), ": ");
    }

    if (numPages == 1) return text;
    return text + "\n" + std::to_string (found.size()) + " presets, page " + std::to_string (page) + " of " + std::to_string (numPages)
             + (page < numPages ? "; presets('" + words + "', page=" + std::to_string (page + 1) + ") has more" : "");
}

std::string presetNames (std::string_view device)
{
    std::string text;
    std::size_t count = 0;

    for (auto& p : presets::all())
        if (p.device == device && ++count <= longestList) text += (count == 1 ? "" : ", ") + p.name;

    return text + (count > longestList ? " and " + std::to_string (count - longestList) + " more" : "");
}

void addPresetCommands (Registry& r)
{
    r.add<PresetLoad>();
    r.add<PresetSave>();
}
}
