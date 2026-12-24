#include "PresetText.h"
#include "base/OldNames.h"
#include "devices/Catalog.h"
#include "modulation/Parameters.h"
#include <map>
#include <optional>

namespace daw::presets
{
namespace
{
constexpr int numMacros = 8, mostDevices = 16;                  // far more than any sound needs, but a file can come from anyone

std::vector<std::string> words (const juce::String& text)
{
    std::vector<std::string> list;
    for (auto& w : juce::StringArray::fromTokens (text, " ,\t", {})) if (w.isNotEmpty()) list.push_back (w.toStdString());
    return list;
}

std::string joined (const std::vector<std::string>& list)
{
    std::string text;
    for (auto& w : list) text += (text.empty() ? "" : " ") + w;
    return text;
}

std::string settingsText (const Settings& settings)
{
    std::string text;
    for (auto& [setting, value] : settings) text += setting + " = " + value + "\n";
    return text;
}

/** "eq2" as the second of "eq". The id of a type can end in a digit itself. */
std::optional<std::pair<std::string, int>> typeAndNumber (const std::string& name)
{
    if (const auto* type = devices::findType (name)) return std::pair { std::string (type->id), 1 };

    for (auto digits = name.size(); digits > 1 && std::isdigit ((unsigned char) name[digits - 1]) && name.size() - digits < 3;)
    {
        --digits;
        if (const auto* type = devices::findType (std::string_view (name).substr (0, digits)); name[digits] != '0' && type != nullptr)
            return std::pair { std::string (type->id), std::stoi (name.substr (digits)) };
    }

    return {};
}

/** The names that a device, its setting and the choice made there have now, if the preset is from before
    they changed. What isn't known stays as it is and is reported when the preset is used. */
void useCurrentNames (std::string& device, std::string& setting, std::string* value = nullptr)
{
    const auto found = typeAndNumber (device);
    if (! found) return;
    device = found->first + (found->second > 1 ? std::to_string (found->second) : "");

    const auto nameNow = currentName (setting), valueNow = value != nullptr ? currentName (*value) : std::string();
    if (nameNow == setting && (value == nullptr || valueNow == *value)) return;
    const auto processor = devices::findType (found->first)->create();

    for (auto& p : processor->parameters())
        if (p.id == setting || p.id == nameNow)
        {
            setting = p.id;
            if (value != nullptr && std::ranges::find (p.choices, valueNow) != p.choices.end()) *value = valueNow;
            return;
        }
}

/** The same for everything in a preset. */
void useCurrentNames (Preset& preset)
{
    for (auto& [setting, value] : preset.settings) useCurrentNames (preset.device, setting, &value);

    for (auto& next : preset.following)
        for (auto& [setting, value] : next.settings) useCurrentNames (next.type, setting, &value);

    for (auto& macro : preset.macros)
        for (auto& target : macro.targets) useCurrentNames (target.device, target.setting);

    for (auto& modulator : preset.modulators)
        for (auto& [name, value] : modulator.settings)
        {
            const auto dot = value.find ('.'), end = std::min (value.find (' '), value.size());
            if (name != "route" || dot >= end) continue;
            std::string part = value.substr (0, dot), setting = value.substr (dot + 1, end - dot - 1);
            useCurrentNames (part, setting);
            value = part + "." + setting + value.substr (end);
        }
}

int macroNumber (const std::string& key)
{
    return key.size() == 6 && key.starts_with ("macro") && key[5] >= '1' && key[5] <= '0' + numMacros ? key[5] - '0' : 0;
}

/** Synths have settings called macro1 too, whose values are numbers. */
bool isNumber (const std::string& value)    { return std::string_view ("+-.0123456789").find (value.front()) != std::string_view::npos; }

Result<Preset::Macro> parseMacro (int number, const juce::String& text)
{
    Preset::Macro macro;
    macro.number = number;
    macro.name = text.upToFirstOccurrenceOf (":", false, false).trim().toStdString();
    const auto wrong = [&] (const juce::String& part) { return Error { "'" + part.toStdString() + "' is not a target of a macro; write device.setting 20%..80%" }; };
    if (macro.name.empty()) return Error { "a macro needs a name" };

    for (auto& part : juce::StringArray::fromTokens (text.fromFirstOccurrenceOf (":", false, false), ",", {}))
    {
        const auto target = part.trim();
        const auto what = target.upToFirstOccurrenceOf (" ", false, false), rest = target.fromFirstOccurrenceOf (" ", false, false);
        const auto range = rest.upToFirstOccurrenceOf (" curve=", false, false);
        Preset::Target t { what.upToFirstOccurrenceOf (".", false, false).toStdString(), what.fromFirstOccurrenceOf (".", false, false).toStdString(),
                           range.upToFirstOccurrenceOf ("..", false, false).trim().toStdString(), range.fromFirstOccurrenceOf ("..", false, false).trim().toStdString(),
                           rest.fromFirstOccurrenceOf (" curve=", false, false).trim().toStdString() };
        if (t.device.empty() || t.setting.empty() || t.from.empty() || t.to.empty()) return wrong (target);
        if (std::any_of (macro.targets.begin(), macro.targets.end(), [&] (auto& other) { return other.device == t.device && other.setting == t.setting; }))
            return Error { macro.name + " moves " + t.device + "." + t.setting + " twice" };
        macro.targets.push_back (std::move (t));
    }

    if (macro.targets.empty()) return wrong (text);
    return macro;
}

struct Parser
{
    Preset preset;
    bool isChain = false;
    int numDevices = 0;
    std::map<std::string, int> devicesOfType;
    Settings* section = nullptr;                        // null while in the lines at the top

    Status startSection (const juce::String& line)
    {
        const auto inside = line.substring (1, line.length() - 1).trim();
        const auto header = words (inside);
        const auto wrong = [&] (const std::string& why) { return Error { "[" + inside.toStdString() + "] " + why }; };

        if (header.size() == 2 && header[0].size() >= 2 && header[0].size() <= 3 && header[0][0] == 'm' && std::isdigit ((unsigned char) header[0][1]))
        {
            if (modulation::findType (header[1]) == nullptr) return wrong ("is a modulator that this version doesn't have");
            if (std::any_of (preset.modulators.begin(), preset.modulators.end(), [&] (auto& m) { return m.name == header[0]; })) return wrong ("is there twice");
            section = &preset.modulators.emplace_back (Preset::Modulator { header[0], header[1], {} }).settings;
            return Ok {};
        }

        if (header.size() != 1) return wrong ("is neither a device nor a modulator");
        if (! isChain) return wrong ("needs 'chain' as the first line");
        const auto type = typeAndNumber (header[0]);
        if (! type) return wrong ("is a device that this version doesn't have");
        if (++devicesOfType[type->first] != type->second) return wrong ("is out of order; a second one of a kind is called [" + type->first + "2]");

        if (++numDevices > mostDevices) return Error { "a preset can have " + std::to_string (mostDevices) + " devices at most" };

        if (numDevices == 1)
        {
            preset.device = type->first;
            section = &preset.settings;
        }
        else section = &preset.following.emplace_back (Preset::Device { type->first, {} }).settings;

        return Ok {};
    }

    Status readTop (const std::string& key, const std::string& value)
    {
        const int number = macroNumber (key);

        if (key == "device" && ! isChain)   preset.device = value;
        else if (key == "category")         preset.category = joined (words (value));
        else if (key == "character")        preset.characters = words (value);
        else if (key == "genres")           preset.genres = words (value);
        else if (key == "note")             preset.note = value;
        else if (key == "tags")             preset.tags = value;
        else if (number > 0 && (isChain || ! isNumber (value)))
        {
            auto macro = parseMacro (number, juce::String::fromUTF8 (value.c_str()));
            if (! macro) return macro.error();
            if (std::any_of (preset.macros.begin(), preset.macros.end(), [&] (auto& m) { return m.number == number; })) return Error { key + " is there twice" };
            preset.macros.push_back (std::move (*macro));
        }
        else if (isChain)                   return Error { "'" + key + "' stands before the first device; settings belong below a line such as [reverb]" };
        else                                preset.settings.emplace_back (key, value);

        return Ok {};
    }

    /** Macros and modulators may only point at devices that are there. */
    Status checkNames() const
    {
        auto names = preset.deviceNames();
        for (auto& m : preset.modulators) names.push_back (m.name);

        const auto check = [&] (const std::string& device, const std::string& by) -> Status
        {
            if (std::find (names.begin(), names.end(), device) != names.end()) return Ok {};
            return Error { by + " moves something on '" + device + "', which isn't in the preset" };
        };

        for (auto& m : preset.macros)
            for (auto& t : m.targets)
                if (auto status = check (t.device, m.name); ! status) return status;

        for (auto& m : preset.macros) names.push_back ("macro" + std::to_string (m.number));

        for (auto& m : preset.modulators)
            for (auto& [setting, value] : m.settings)
                if (setting == "route")
                    if (auto status = check (value.substr (0, value.find ('.')), m.name); ! status) return status;

        return Ok {};
    }
};
}

std::vector<std::string> Preset::deviceNames() const
{
    std::vector<std::string> names { device };
    std::map<std::string, int> count { { device, 1 } };

    for (auto& d : following)
        names.push_back (d.type + (++count[d.type] > 1 ? std::to_string (count[d.type]) : ""));

    return names;
}

std::string Preset::toString() const
{
    // Outside a chain, a macro called "808" would be read as the value of a synth's own macro.
    const bool asChain = isChain() || std::any_of (macros.begin(), macros.end(), [] (auto& m) { return isNumber (m.name); });
    std::string text = asChain ? "chain\n" : "device = " + device + "\n";
    if (! category.empty())   text += "category = " + category + "\n";
    if (! characters.empty()) text += "character = " + joined (characters) + "\n";
    if (! genres.empty())     text += "genres = " + joined (genres) + "\n";
    if (! note.empty())       text += "note = " + note + "\n";
    if (! tags.empty())       text += "tags = " + tags + "\n";

    for (auto& m : macros)
    {
        text += "macro" + std::to_string (m.number) + " = " + m.name;
        for (std::size_t i = 0; i < m.targets.size(); ++i)
            text += (i == 0 ? ": " : ", ") + m.targets[i].device + "." + m.targets[i].setting + " " + m.targets[i].from + ".." + m.targets[i].to
                        + (m.targets[i].curve.empty() ? "" : " curve=" + m.targets[i].curve);
        text += "\n";
    }

    if (! asChain) return text + "\n" + settingsText (settings);

    const auto names = deviceNames();
    const auto section = [&] (const std::string& header, const Settings& s) { text += "\n[" + header + "]\n" + settingsText (s); };
    section (names[0], settings);
    for (std::size_t i = 0; i < following.size(); ++i) section (names[i + 1], following[i].settings);
    for (auto& m : modulators) section (m.name + " " + m.type, m.settings);
    return text;
}

Result<Preset> parse (std::string name, const juce::String& text)
{
    Parser parser;
    parser.preset.name = std::move (name);
    bool isFirst = true;

    for (const auto& raw : juce::StringArray::fromLines (text))
    {
        const auto line = raw.trim();
        if (line.isEmpty() || line.startsWithChar ('#')) continue;

        if (std::exchange (isFirst, false) && line == "chain")
        {
            parser.isChain = true;
            continue;
        }

        if (line.startsWithChar ('[') && line.endsWithChar (']'))
        {
            if (auto status = parser.startSection (line); ! status) return status.error();
            continue;
        }

        const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim().toStdString();
        const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim().toStdString();
        if (key.empty() || value.empty()) return Error { "'" + line.toStdString() + "' is not a setting" };

        if (parser.section != nullptr) parser.section->emplace_back (key, value);
        else if (auto status = parser.readTop (key, value); ! status) return status.error();
    }

    if (parser.isChain && parser.numDevices == 0) return Error { "it has no devices" };
    const auto* type = devices::findType (parser.preset.device);
    if (type == nullptr) return Error { "it is for a device that this version doesn't have" };
    parser.preset.device = type->id;
    useCurrentNames (parser.preset);
    if (auto status = parser.checkNames(); ! status) return status.error();
    return std::move (parser.preset);
}
}
