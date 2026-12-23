#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct PresetLoad
{
    static constexpr std::string_view id = "preset.load";
    static constexpr std::string_view doc = "Load a preset into a built-in device. read(\"presets('snare')\") finds them.";
    static constexpr std::string_view example = "s = track.add('Snare'); d = device.add(s, 'drum'); preset.load(d, 'Tight Snare')";

    struct Args { DeviceRef device; std::string preset; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device to change"),
        arg ("preset", &Args::preset, "Name of a preset for this kind of device")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PresetSave
{
    static constexpr std::string_view id = "preset.save";
    static constexpr std::string_view doc = "Save a built-in device's settings as a preset for every project. Undo doesn't delete it.";
    static constexpr std::string_view example = "s = track.add('Snare'); d = device.add(s, 'drum'); d.model = 'Snare'; preset.save(d, 'My snare', tags='snare dry')";

    struct Args { DeviceRef device; std::string name, tags; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device whose settings to save"),
        arg ("name",   &Args::name,   "Name for the preset"),
        arg ("tags",   &Args::tags,   "Words to find it by").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The presets that have every word, one on each line. */
std::string listPresets (std::string_view words);

/** The names of a device's presets, for its help. Empty if it has none. */
std::string presetNames (std::string_view device);

void addPresetCommands (Registry&);
}
