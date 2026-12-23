#include "PresetCommands.h"
#include "base/Text.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "library/Presets.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t longestList = 40;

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
}

Result<Ok> PresetLoad::run (Transaction& t, const Args& a)
{
    const auto device = builtInDevice (t.project, a.device);
    if (! device) return device.error();
    const auto preset = presets::find (a.preset, (*device)->type()->id);
    if (! preset) return preset.error();

    const auto properties = presetProperties (**device);
    std::map<std::string, std::string> wanted;

    // What a preset doesn't mention goes back to its default, except for the sample.
    for (auto& p : properties)
        if (p.name != "sample") wanted[p.name] = defaultOf (**device, p);

    for (auto& [name, value] : preset->settings) wanted[name] = value;

    for (auto& p : properties)
        if (const auto value = wanted.find (p.name); value != wanted.end())
        {
            if (auto status = setProperty (t, a.device, p, value->second); ! status)
                return Error { "the preset '" + preset->name + "' has a wrong " + p.name + ": " + status.error().message };

            wanted.erase (value);
        }

    if (! wanted.empty()) t.notice ("the preset has settings this version doesn't know, such as " + wanted.begin()->first);
    return Ok {};
}

Result<Ok> PresetSave::run (Transaction& t, const Args& a)
{
    const auto device = builtInDevice (t.project, a.device);
    if (! device) return device.error();

    presets::Preset preset;
    preset.name = a.name;
    preset.device = (*device)->type()->id;

    // It becomes a line of a text file.
    preset.tags = juce::String::fromUTF8 (a.tags.c_str()).replaceCharacters ("\r\n,", "   ").trim().toStdString();

    for (auto& p : presetProperties (**device))
        if (const auto value = p.get (t.project, a.device); value != defaultOf (**device, p) && ! (p.name == "sample" && value == "none"))
            preset.settings.emplace_back (p.name, value);

    // An agent may add presets, but not replace the user's.
    const bool mayReplace = ! t.mayUseFile;
    if (auto status = presets::checkCanSave (preset, mayReplace); ! status) return status;
    t.whenDone ([=] { return presets::save (preset, mayReplace); });
    t.notice ("saved the preset '" + preset.name + "'");
    return Ok {};
}

std::string listPresets (std::string_view words)
{
    const auto found = presets::search (words);
    if (found.empty()) return "no preset has these words";
    std::string text;

    for (std::size_t i = 0; i < std::min (found.size(), longestList); ++i)
        text += (i == 0 ? "" : "\n") + quoteText (found[i].name) + " " + found[i].device + (found[i].isFactory ? "" : " (user's)")
                  + (found[i].tags.empty() ? "" : ": " + quoteUnlessWord (found[i].tags));

    return text + (found.size() > longestList ? "\n... " + std::to_string (found.size() - longestList) + " more; use more words" : "");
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
