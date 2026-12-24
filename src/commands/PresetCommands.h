#pragma once

#include "commands/Registry.h"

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

struct PresetUse
{
    static constexpr std::string_view id = "preset.use";
    static constexpr std::string_view doc = "Let a track play an instrument preset of any device. It takes the place of the track's first instrument and of what that one's preset brought, also note effects. Whatever else was added stays.";
    static constexpr std::string_view example = "b = track.add('Bell'); preset.use(b, 'Glass Bell'); preset.use(b, 'Clean 808')";

    struct Args { TrackRef track; std::string preset; std::optional<std::string> device; std::optional<DeviceRef> instead; };
    using Out = DeviceRef;

    static constexpr auto args = std::tuple {
        arg ("track",  &Args::track,  "Track that plays it"),
        arg ("preset", &Args::preset, "Its name"),
        arg ("device", &Args::device, "The device it is for, if two have a preset of this name"),
        arg ("instead", &Args::instead, "Which of the track's instruments it replaces, if there are several; the first without it")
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

/** The devices that came with one preset, if this is one of them, in their order. Otherwise only this one. */
std::vector<DeviceRef> devicesOfPreset (const Project&, DeviceRef);

/** The presets that every word fits, the best first and one on each line. The query may also hold
    category=, character=, genre= and device= before a word, and page=2 for more. */
std::string listPresets (std::string_view query);

/** The names of a device's presets, for its help. Empty if it has none. */
std::string presetNames (std::string_view device);

void addPresetCommands (Registry&);
}
