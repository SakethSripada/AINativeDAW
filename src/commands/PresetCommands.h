#pragma once

#include "commands/Registry.h"
#include "library/PresetText.h"

namespace daw::commands
{
struct PresetLoad
{
    static constexpr std::string_view id = "preset.load";
    static constexpr std::string_view doc = "Load a preset into a built-in device. read(\"presets('dark bell')\") finds them. "
                                             "One that is a chain adds the other devices behind this one, and its macros and modulators to the track, in place of what the last one brought. "
                                             "A preset for a note effect alone leaves the instrument that came with it.";
    static constexpr std::string_view example = "b = track.add('Bell'); d = device.add(b, 'wavetable'); preset.load(d, 'Glass Bell')";

    struct Args { DeviceRef device; std::string preset; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device to change"),
        arg ("preset", &Args::preset, "Name of a preset for this kind of device, or of a chain that starts with one")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PresetSave
{
    static constexpr std::string_view id = "preset.save";
    static constexpr std::string_view doc = "Save built-in devices with their settings, and the macros and modulators on their track that move them, as a preset for every project. Undo doesn't delete it.";
    static constexpr std::string_view example = "s = track.add('Snare'); d = device.add(s, 'drum'); r = device.add(s, 'reverb'); preset.save([d, r], 'My snare', category='drum snare', genres='trap')";

    struct Args { std::vector<DeviceRef> devices; std::string name, tags, category, character, genres, note; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("devices", &Args::devices, "Devices to save, all on one track. One that a chain was loaded into brings the rest of the chain"),
        arg ("name",    &Args::name,    "Name for the preset"),
        arg ("tags",    &Args::tags,    "Other words to find it by").optional(),
        arg ("category",  &Args::category,  "Where it belongs, such as bass sub or space hall; a wrong one lists them").optional(),
        arg ("character", &Args::character, "Up to four words for how it sounds, such as dark soft").optional(),
        arg ("genres",    &Args::genres,    "Up to four genres it suits").optional(),
        arg ("note",      &Args::note,      "Note to hear it with, such as F1").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** Sets up a device, and the rest of a chain behind it, as the preset says. It is told which of the catalog's sounds
    this is, which can also be a recording or a device as it comes. */
Status loadPreset (Transaction&, DeviceRef, const presets::Preset&, const std::string& soundId);

/** The devices that came with one preset, if this is one of them, in their order. Otherwise only this one. */
std::vector<DeviceRef> devicesOfPreset (const Project&, DeviceRef);

/** The presets that every word fits, the best first and one on each line. The query may also hold
    category=, character=, genre= and device= before a word, and page=2 for more. */
std::string listPresets (std::string_view query);

/** The names of a device's presets, for its help. Empty if it has none. */
std::string presetNames (std::string_view device);

void addPresetCommands (Registry&);
}
