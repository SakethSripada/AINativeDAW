#include "PresetCommands.h"
#include "base/Text.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "commands/PresetModulation.h"
#include "commands/PresetSound.h"
#include "commands/Routing.h"
#include "devices/DevicePlugin.h"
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

/** True for a device that came with a chain, behind its first. */
bool isInsideChain (const te::Plugin& device)   { return device.state.hasProperty (ids::presetChain) && ! device.state.hasProperty (ids::startsPresetChain); }

/** The devices right behind this one that came with it in a chain. One that was moved away, or
    that something else now stands in front of, isn't part of it any more. */
std::vector<te::Plugin*> restOfChain (const Project& project, const te::Plugin& first)
{
    const auto chain = first.state[ids::presetChain];
    std::vector<te::Plugin*> rest;
    if (! first.state.hasProperty (ids::startsPresetChain)) return rest;

    const auto devices = project.devicesOn (channelOf (project, first));
    auto next = std::find (devices.begin(), devices.end(), &first);
    while (next != devices.end() && ++next != devices.end() && (*next)->state[ids::presetChain] == chain && isInsideChain (**next))
        rest.push_back (*next);
    return rest;
}

DeviceRef refOf (const te::Plugin& device)      { return { Project::numberOf (device.state) }; }

void rememberPreset (Transaction& t, te::Plugin& device, const std::string& name)
{
    const auto before = device.state[ids::presetName].toString().toStdString();
    device.state.setProperty (ids::presetName, juce::String::fromUTF8 (name.c_str()), &t.project.undo());
    if (before != name) t.changed (refOf (device), "preset", before.empty() ? "none" : before, name);
}
}

std::vector<DeviceRef> devicesOfPreset (const Project& project, DeviceRef device)
{
    const auto* plugin = project.device (device.number);
    if (plugin == nullptr) return { device };

    for (auto* first : project.devicesOn (channelOf (project, *plugin)))
    {
        const auto rest = restOfChain (project, *first);
        if (first != plugin && std::ranges::count (rest, plugin) == 0) continue;
        std::vector<DeviceRef> all { refOf (*first) };
        for (auto* next : rest) all.push_back (refOf (*next));
        return all;
    }

    return { device };
}

Result<Ok> PresetLoad::run (Transaction& t, const Args& a)
{
    const auto found = builtInDevice (t.project, a.device);
    if (! found) return found.error();
    const te::Plugin::Ptr first (t.project.device (a.device.number));
    const auto preset = presets::find (a.preset, (*found)->type()->id);
    if (! preset) return preset.error();
    if (const auto missing = missingSound (*preset); ! missing.empty()) return Error { "the preset '" + preset->name + "' can't be used: " + missing };

    const auto channel = channelOf (t.project, *first);
    auto rest = restOfChain (t.project, *first);

    // A pattern for the arpeggiator in front of an instrument isn't meant to take the instrument away.
    const bool keepsInstrument = isForNotes (*preset) && std::ranges::any_of (rest, [] (auto* d) { return d->isSynth(); });
    if (keepsInstrument) rest.clear();
    const bool isPart = keepsInstrument || devicesOfPreset (t.project, a.device).front().number != a.device.number;
    DeviceChain chain { channel, { a.device } };

    // What moves a single device in a chain belongs to the chain, not to that device's preset.
    if (! isPart)
    {
        for (auto* old : rest) chain.devices.push_back (refOf (*old));
        removeModulation (t, chain);
        chain.devices.resize (1);
    }

    for (auto* old : rest)
    {
        t.removed (refOf (*old));
        old->deleteFromParent();
    }

    if (auto status = apply (t, a.device, preset->settings, preset->name); ! status) return status;

    auto& undo = t.project.undo();
    rememberPreset (t, *first, preset->name);
    if (! preset->following.empty())
    {
        first->state.setProperty (ids::presetChain, a.device.number, &undo);
        first->state.setProperty (ids::startsPresetChain, true, &undo);
    }
    else if (! isPart)
    {
        first->state.removeProperty (ids::presetChain, &undo);
        first->state.removeProperty (ids::startsPresetChain, &undo);
    }

    auto* list = t.project.deviceListOf (channel);

    // An instrument goes behind all note effects, and the chain has to stay together.
    if (changesNotes (*first) && ! preset->following.empty())
    {
        first->removeFromParent();
        if (auto status = insertDevice (t, *first, channel, std::numeric_limits<int>::max()); ! status) return status;
    }

    int place = list->indexOf (first.get()) + 1;
    bool onlyNoteEffects = changesNotes (*first);

    for (auto& next : preset->following)
    {
        const te::Plugin::Ptr device = t.project.edit().getPluginCache().createNewPlugin (devices::DevicePlugin::createState (next.type));
        if (device == nullptr) return Error { "the device could not be created" };
        if ((device->isSynth() || changesNotes (*device)) && ! onlyNoteEffects)
            return Error { "the preset '" + preset->name + "' has " + (device->isSynth() ? "an instrument" : "a note effect") + " behind another device" };

        if (device->isSynth() && std::ranges::any_of (t.project.devicesOn (channel), [] (auto* d) { return d->isSynth(); }))
            t.notice ("the preset brings an instrument, and " + channel.toString() + " had one already; both play now");

        onlyNoteEffects = onlyNoteEffects && changesNotes (*device);
        if (auto status = insertDevice (t, *device, channel, place++); ! status) return status;
        const auto ref = t.project.assignRef (device->state, Kind::device);
        t.added (ref);
        chain.devices.push_back ({ ref.number });
        device->state.setProperty (ids::presetChain, a.device.number, &undo);
        if (auto status = apply (t, { ref.number }, next.settings, preset->name); ! status) return status;
        if (device->isSynth()) rememberPreset (t, *device, preset->name);        // whose sound this is, also behind note effects
    }

    if (first->canSidechain() && ! first->getSidechainSourceID().isValid() && juce::StringArray::fromTokens (juce::String (preset->tags), false).contains ("sidechain"))
        t.notice ("this preset is made for a sidechain: " + Ref (a.device).toString() + ".sidechain = the track that it should make room for");

    if (auto status = addModulation (t, chain, *preset); ! status) return status;
    return Ok {};
}

Result<DeviceRef> PresetUse::run (Transaction& t, const Args& a)
{
    std::vector<presets::Preset> found;
    const auto* wanted = a.device ? devices::findType (*a.device) : nullptr;
    for (auto& p : presets::all())
        if (juce::String::fromUTF8 (p.name.c_str()).equalsIgnoreCase (juce::String::fromUTF8 (a.preset.c_str())) && (! a.device || (wanted != nullptr && p.device == wanted->id))) found.push_back (std::move (p));

    if (found.empty()) return Error { "there is no preset '" + a.preset + "'" + (a.device ? " for " + *a.device : "") + "; read(\"presets('dark bell')\") finds them" };
    if (found.size() > 1 && std::ranges::any_of (found, [&] (auto& p) { return p.device != found.front().device; }))
        return Error { "'" + a.preset + "' is a preset of " + found.front().device + " and of " + found.back().device + "; say which with device=" };

    const auto& preset = found.front();
    if (! playsNotes (preset)) return Error { "'" + preset.name + "' is for an effect; use device.add(" + Ref (a.track).toString() + ", '" + preset.device + "', preset='" + preset.name + "')" };
    if (const auto missing = missingSound (preset); ! missing.empty()) return Error { "the preset '" + preset.name + "' can't be used: " + missing };

    // The preset takes the place of one instrument. Others were added to play along with it.
    auto instruments = t.project.devicesOn (a.track);
    std::erase_if (instruments, [] (auto* d) { return ! d->isSynth(); });
    auto* old = instruments.empty() ? nullptr : instruments.front();

    if (a.instead)
    {
        const auto chosen = std::ranges::find (instruments, a.instead->number, [] (auto* d) { return Project::numberOf (d->state); });
        if (chosen == instruments.end()) return Error { Ref (*a.instead).toString() + " is not an instrument on " + Ref (a.track).toString() };
        old = *chosen;
    }

    std::string others;
    for (auto* d : instruments) if (d != old) others += (others.empty() ? "" : ", ") + Ref (refOf (*d)).toString();
    if (! others.empty()) t.notice (Ref (a.track).toString() + " still plays " + others + " too");

    std::optional<DeviceRef> kept;
    std::optional<int> place;

    if (old != nullptr)
    {
        const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (old);
        const DeviceChain chain { a.track, devicesOfPreset (t.project, refOf (*old)) };
        const bool isFirst = chain.devices.front().number == Project::numberOf (old->state);

        // An instrument of the same kind stays, with what was automated and set around it.
        if (isFirst && builtIn != nullptr && builtIn->type() != nullptr && builtIn->type()->id == preset.device) kept = refOf (*old);
        else
        {
            if (! others.empty()) place = t.project.deviceListOf (a.track)->indexOf (t.project.device (chain.devices.front().number));
            removeModulation (t, chain);
            if (auto done = DeviceDelete::run (t, { chain.devices }); ! done) return done.error();
        }
    }

    if (! kept)
    {
        const auto added = addDevice (t, { { a.track }, { preset.device, {} }, {} }, place);
        if (! added) return added.error();
        kept = *added;
    }

    if (auto status = PresetLoad::run (t, { *kept, preset.name }); ! status) return status.error();
    for (auto device : devicesOfPreset (t.project, *kept)) if (t.project.device (device.number)->isSynth()) return device;
    return *kept;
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

    DeviceChain places { channelOf (t.project, *chain.front()), {} };

    for (auto* device : chain)
    {
        const auto ref = refOf (*device);
        places.devices.push_back (ref);
        presets::Settings settings;
        for (auto& p : presetProperties (*device))
            if (const auto value = valueWithMacros (t.project, ref, p); value != defaultOf (*device, p) && ! (p.name == "sample" && value == "none"))
                settings.emplace_back (p.name, value);

        if (device == chain.front()) preset.settings = std::move (settings);
        else                         preset.following.push_back ({ std::string (device->type()->id), std::move (settings) });
    }

    readModulation (t, places, preset);

    // What was saved is what the devices play from now on.

    // An agent may add presets, but not replace the user's.
    const bool mayReplace = ! t.mayUseFile;
    if (auto status = presets::checkCanSave (preset, mayReplace); ! status) return status;
    t.whenDone ([=] { return presets::save (preset, mayReplace); });

    // From now on it is what these devices play.
    for (auto ref : places.devices)
        if (auto* device = t.project.device (ref.number); ref.number == places.devices.front().number || device->isSynth())
            rememberPreset (t, *device, preset.name);

    t.notice ("saves the preset '" + preset.name + "'" + (chain.size() > 1 ? " with " + std::to_string (chain.size()) + " devices" : ""));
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

    auto found = presets::search (words);
    const bool isExact = ! found.empty();
    if (! isExact) found = presets::closest (words);

    // Those that can't be used on this machine come last.
    std::set<std::string> unusable;
    for (auto& p : found) if (! missingSound (p).empty()) unusable.insert (p.device + "/" + p.name);
    const auto isMissing = [&] (auto& p) { return unusable.contains (p.device + "/" + p.name); };
    std::ranges::stable_partition (found, [&] (auto& p) { return ! isMissing (p); });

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
        if (isMissing (p)) text += " (its sound pack isn't installed)";

        // Some of it was written by others, so it is shown as one quoted text.
        auto described = p.category;
        for (auto& more : { list (p.characters), list (p.genres), p.tags })
            if (! more.empty()) described += (described.empty() ? "" : ", ") + more;
        add (described.empty() ? "" : quoteUnlessWord (described), ": ");
    }

    if (! isExact) text.insert (0, "no preset has all of these words; closest:\n");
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
    r.add<PresetUse>();
    r.add<PresetSave>();
}
}
