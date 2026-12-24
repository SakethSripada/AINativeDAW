#include "DeviceCommands.h"
#include "DeviceSettings.h"
#include "PresetCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "dsp/synth/Connections.h"
#include "dsp/synth/SynthEngine.h"
#include <map>

/** What help() says about built-in devices. One with hundreds of settings is told in sections, so
    that an agent reads only the part that it works on. */
namespace daw::commands
{
namespace
{
/** More settings than this, not counting equal parts, are told in sections. */
constexpr std::size_t mostAtOnce = 60;

/** Longer lists of choices are only named, and written out in the help for the setting itself. */
constexpr std::size_t mostChoices = 15;

std::string sortOf (const dsp::Processor& device)
{
    return device.isInstrument() ? " (instrument)" : device.changesNotes() ? " (note effect, goes before the instrument)" : "";
}

std::string sectionOf (std::string_view id)
{
    const auto dot = id.find ('.');
    return std::string (dot == std::string_view::npos ? std::string_view() : id.substr (0, dot));
}

/** In a list of many, or in full. */
std::string describeParameter (const dsp::ParameterInfo& info, const devices::DeviceType& type, bool isFull)
{
    if (isFull) return "\n  " + helpForParameter (Kind::device, info, "automated");

    const auto p = parameterProperty (Kind::device, info);
    const auto range = p.choices.size() <= mostChoices ? printRange (p) : std::to_string (p.choices.size()) + " choices, see help('" + std::string (type.id) + " " + p.name + "')";
    return "\n  " + std::string (info.id.substr (info.id.find ('.') + 1)) + " " + range + " (" + (info.choices.empty() ? printNumber (info.defaultValue, p.unit) : p.choices[(std::size_t) info.defaultValue])
             + "): " + std::string (info.description.empty() ? info.name : info.description) + (info.automatable ? "" : " Can't be automated");         // the name says no more than the id
}

std::string describeText (const dsp::Processor& device, std::size_t index, bool isFull = true)
{
    const auto& info = device.data()[index];
    if (! isFull) return "\n  " + std::string (info.id.substr (info.id.find ('.') + 1)) + ": " + std::string (info.description) + (info.example.empty() ? "" : " Example: " + std::string (info.example));
    return "\n  " + std::string (device.data()[index].id) + ": " + textSetting (device.data()[index], index).doc;
}

/** Everything that can move, grouped by the unit that amounts are written in. */
std::string describeConnections (const dsp::polysynth::SynthEngine& synth)
{
    const auto& table = synth.table();
    std::string text = "\n  sources:";
    for (std::size_t i = 1; i < table.sourceNames.size(); ++i) text += (i > 1 ? ", " : " ") + std::string (table.sourceNames[i]);

    std::map<std::string, std::string> targets;
    for (std::size_t i = 1; i < table.destinations.size(); ++i)
    {
        const auto scale = dsp::polysynth::amountScale (table, (int) i);
        targets[scale.isFactor() ? "a factor such as x4" : std::string (scale.unit)] += " " + std::string (table.destinations[i].id);
    }

    for (auto& [unit, names] : targets) text += "\n  targets in " + unit + ":" + names;
    return text + "\n  mod1.amount to mod" + std::to_string (dsp::polysynth::numModSlots) + ".amount scale the connections in their order, 0..200%, for automation and macros";
}

/** One part of a device, or a single setting. Empty if it has no such part. */
std::string helpForSection (const devices::DeviceType& type, const std::string& section)
{
    const auto device = type.create();
    std::string text;

    // Texts outside of any part are already in the help for the whole device.
    for (std::size_t i = 0; i < device->data().size(); ++i)
        if (const auto id = device->data()[i].id; id == section || sectionOf (id) == section) text += describeText (*device, i, id == section);

    if (const auto* synth = dynamic_cast<const dsp::polysynth::SynthEngine*> (device.get()); synth != nullptr && section == "connections")
        text += describeConnections (*synth);

    for (auto& info : device->parameters())
        if (info.id != devices::bypassId && (info.id == section || sectionOf (info.id) == section || (section == "main" && sectionOf (info.id).empty())))
            text += describeParameter (info, type, info.id == section);

    if (text.empty()) return {};
    const bool hasPrefix = std::none_of (device->parameters().begin(), device->parameters().end(), [&] (auto& info) { return info.id == section; }) && section != "main" && section != "connections";
    return std::string (type.id) + " " + section + (hasPrefix ? ", where " + section + ". goes in front of each name:" : ":") + text;
}

/** "osc1 to osc2, sub, env1 to env4". What scales the connections is told with them. */
std::string listSections (const dsp::Processor& device)
{
    std::vector<std::string> sections;
    for (auto& info : device.parameters())
        if (const auto s = sectionOf (info.id); ! s.empty() && ! s.starts_with ("mod") && std::find (sections.begin(), sections.end(), s) == sections.end()) sections.push_back (s);

    const auto nameOf = [] (const std::string& s) { return s.substr (0, s.find_last_not_of ("0123456789") + 1); };
    std::string text;
    for (std::size_t i = 0; i < sections.size();)
    {
        auto last = i;
        while (sections[i].ends_with ('1') && last + 1 < sections.size() && nameOf (sections[last + 1]) == nameOf (sections[i])) ++last;
        text += ", " + sections[i] + (last > i ? " to " + sections[last] : "");
        i = last + 1;
    }

    return text;
}
}

std::string helpForDevice (const std::string& topic)
{
    std::string text;

    if (topic == "devices")
    {
        std::string_view category;
        for (auto& type : devices::catalog())
        {
            if (std::exchange (category, type.category) != type.category) text += (text.empty() ? "" : "\n") + std::string (category) + ":";
            text += "\n  " + std::string (type.id) + sortOf (*type.create()) + ": " + std::string (type.description);
        }
        return text + "\nInstalled plugins can be added by name too; read(\"plugins('reverb')\") finds them";
    }

    const auto* type = devices::findTypeByName (topic);
    if (const auto space = topic.find (' '); type == nullptr && space != std::string::npos)
        if (const auto* owner = devices::findTypeByName (topic.substr (0, space))) return helpForSection (*owner, topic.substr (space + 1));
    if (type == nullptr) return {};

    const auto device = type->create();
    text = std::string (type->id) + ": " + std::string (type->description);
    const auto isShown = [] (const dsp::ParameterInfo& info) { return ! isRepeat (info.id) && info.id != devices::bypassId; };        // "active" is the way to bypass
    const auto parameters = device->parameters();

    if ((std::size_t) std::count_if (parameters.begin(), parameters.end(), isShown) > mostAtOnce)
    {
        const std::string id (type->id);
        text += "\nIts settings come in parts; help('" + id + " osc1') tells about one, help('" + id + " osc1.table') about one setting.";
        text += "\n  parts: main" + std::string (dynamic_cast<const dsp::polysynth::SynthEngine*> (device.get()) != nullptr ? ", connections" : "") + listSections (*device);
        for (std::size_t i = 0; i < device->data().size(); ++i)
            if (sectionOf (device->data()[i].id).empty()) text += describeText (*device, i);
    }
    else
    {
        if (type->prepareSample != nullptr) text += "\n  sample: " + sampleSetting().doc;
        if (device->hasSidechain()) text += "\n  sidechain: a track to listen to instead of its own input, as in d1.sidechain = 'Kick'; none goes back";
        for (std::size_t i = 0; i < device->data().size(); ++i) text += describeText (*device, i);
        for (auto& info : parameters) if (isShown (info)) text += describeParameter (info, *type, true);

        if (const auto last = parameters.empty() ? std::string_view() : parameters.back().id; isRepeat (last))
            text += "\n  The rest are the same up to " + std::string (last.substr (0, last.find ('.')));
    }

    if (const auto names = presetNames (type->id); ! names.empty()) text += "\npresets: " + names;
    return text;
}

std::string devicesLike (const std::string& topic)
{
    std::string text;

    for (auto* type : devices::findTypesFor (topic))
    {
        text += (text.empty() ? "" : "\n") + std::string (type->id) + ": " + std::string (type->description);

        // A chorus is a modulation device that is set to one.
        for (auto& info : type->create()->parameters())
            if (const auto choice = std::ranges::find_if (info.choices, [&] (auto c) { return juce::String (c.data(), c.size()).equalsIgnoreCase (juce::String (topic)); }); choice != info.choices.end())
            {
                text += "; " + std::string (info.id) + " = " + std::string (*choice);
                break;
            }
    }

    return text;
}
}
