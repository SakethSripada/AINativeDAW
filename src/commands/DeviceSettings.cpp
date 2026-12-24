#include "DeviceSettings.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "commands/TrackSound.h"
#include "devices/DevicePlugin.h"
#include "dsp/sample/SliceEdits.h"
#include "library/Catalog.h"
#include "model/AudioClips.h"

namespace daw::commands
{
namespace
{
const char* kindOf (const dsp::DataInfo& info)
{
    switch (info.kind)
    {
        case dsp::DataInfo::Kind::curve:    return "curve";
        case dsp::DataInfo::Kind::pattern:  return "pattern";
        case dsp::DataInfo::Kind::file:     return "path of a file";
        case dsp::DataInfo::Kind::text:
        case dsp::DataInfo::Kind::installed: break;
    }

    return "text";
}

/** Changes to slices that nothing plays are allowed, because another sample may follow, but not without a word. */
void noticeSlicesPastEnd (Transaction& t, const te::Plugin& device, const std::string& text)
{
    std::string error;
    const auto edits = dsp::SliceEdits::parse (text, error);
    const juce::String path = device.state[ids::sample].toString();
    if (edits == nullptr || ! juce::File::isAbsolutePath (path)) return;
    const auto sample = audioclips::examine (device.engine, juce::File (path));
    if (! sample) return;

    const auto isPast = [&] (double seconds) { return seconds >= sample->seconds; };
    const auto count = std::ranges::count_if (edits->added, isPast) + std::ranges::count_if (edits->removed, isPast) + std::ranges::count_if (edits->tweaks, isPast, &dsp::SliceEdits::Tweak::seconds);
    if (count > 0) t.notice (std::to_string (count) + " of these places " + (count > 1 ? "are" : "is") + " past the end and won't be heard; the sample is only " + printNumber (std::round (sample->seconds * 1000.0) / 1000.0, Unit::seconds) + " long");
}
}

PropertyInfo textSetting (const dsp::DataInfo& info, std::size_t index)
{
    const auto deviceOf = [] (const Project& p, Ref ref) { return dynamic_cast<devices::DevicePlugin*> (p.device (ref.number)); };
    auto doc = std::string (info.name) + ", " + kindOf (info) + ". " + std::string (info.description);
    if (! info.example.empty()) doc += (info.description.ends_with ('.') ? " Example: " : ". Example: ") + std::string (info.example);

    return textProperty (Kind::device, std::string (info.id), doc,
        [=] (const Project& p, Ref ref) { return deviceOf (p, ref)->dataText (index); },
        [=, isFile = info.kind == dsp::DataInfo::Kind::file] (Transaction& t, Ref ref, const std::string& given) -> Status
        {
            constexpr std::size_t longest = 20000;
            auto text = juce::String::fromUTF8 (given.c_str()).trim().toStdString();

            // Presets and lists hold one setting on each line.
            if (std::any_of (text.begin(), text.end(), [] (unsigned char c) { return c < 0x20; })) return Error { "write it on one line" };
            if (text.size() > longest) return Error { "it is longer than " + std::to_string (longest) + " characters" };

            if (isFile && text == "none") text.clear();
            if (isFile && ! text.empty())
            {
                const auto file = readFilePath (t, text);
                if (! file) return file.error();
                if (! file->existsAsFile()) return Error { "there is no file " + text };
                text = file->getFullPathName().toStdString();
            }

            auto* device = deviceOf (t.project, ref);
            if (const auto status = device->setDataText (index, text, t.project.undo()); ! status) return status;
            if (info.id == "slices") noticeSlicesPastEnd (t, *device, text);

            // The recording it was told to play is its sound from now on, whatever preset it had.
            if (info.kind == dsp::DataInfo::Kind::installed)
            {
                const auto sound = library::Catalog::get().find (text.empty() ? std::string (device->type()->id) : text).value_or (library::SoundEntry { .name = text, .kind = "synth" });
                rememberSound (t, *device, { sound.id, sound.name, sound.kind, sound.second });
            }

            return Ok {};
        });
}

//==============================================================================
Result<std::vector<Setting>> parseSettings (std::string_view text)
{
    std::vector<Setting> settings;
    const auto trimmed = [] (std::string_view s) { return juce::String::fromUTF8 (s.data(), (int) s.size()).trim().toStdString(); };

    for (std::size_t at = 0; at < text.size();)
    {
        const auto equals = text.find_first_of ("=;\n", at);
        const auto name = trimmed (text.substr (at, equals == std::string_view::npos ? equals : equals - at));

        if (equals == std::string_view::npos || text[equals] != '=')
        {
            if (! name.empty()) return Error { "'" + shortened (name) + "' has no value; write name=value; name=value" };
            if (equals == std::string_view::npos) break;
            at = equals + 1;
            continue;
        }

        if (name.empty()) return Error { "a value has no name in front of it" };
        at = std::min (text.size(), text.find_first_not_of (" \t", equals + 1));
        std::string value;

        if (at < text.size() && (text[at] == '"' || text[at] == '\''))
        {
            const char quote = text[at++];

            for (; at < text.size() && text[at] != quote; ++at)
            {
                if (text[at] == '\\' && at + 1 < text.size() && (text[at + 1] == quote || text[at + 1] == '\\')) ++at;
                value += text[at];
            }

            if (at++ >= text.size()) return Error { "the quote after " + name + " is never closed" };
            const auto end = std::min (text.size(), text.find_first_of (";\n", at));
            if (! trimmed (text.substr (at, end - at)).empty()) return Error { "a semicolon is missing after " + name };
            at = end;
        }
        else
        {
            const auto end = std::min (text.size(), text.find_first_of (";\n", at));
            value = trimmed (text.substr (at, end - at));
            if (value.empty()) return Error { name + " has no value; '' gives the default of a text" };
            at = end;
        }

        settings.push_back ({ name, value });
        ++at;
    }

    if (settings.empty()) return Error { "there is nothing to set; write name=value; name=value" };
    return settings;
}

Result<Ok> DeviceSet::run (Transaction& t, const Args& a)
{
    if (t.project.device (a.device.number) == nullptr) return Error { "there is no " + Ref (a.device).toString() };
    const auto settings = parseSettings (a.settings);
    if (! settings) return settings.error();

    // Made once, because a synth has hundreds. Those of plugins are looked up one by one.
    const auto known = propertiesOf (t.project, a.device);
    std::string errors;

    for (auto& [name, value] : *settings)
    {
        const auto found = std::find_if (known.begin(), known.end(), [&, wanted = &name] (auto& p) { return p.name == *wanted; });
        const auto property = found != known.end() ? Result<PropertyInfo> (*found) : findProperty (t.project, a.device, name);
        const auto status = property ? setProperty (t, a.device, *property, value) : Status (property.error());
        if (! status) errors += (errors.empty() ? "" : "\n") + (property ? name + ": " : "") + status.error().message;
    }

    if (! errors.empty()) return Error { errors };
    return Ok {};
}
}
