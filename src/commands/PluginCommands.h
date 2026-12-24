#pragma once

#include "Properties.h"
#include "library/Catalog.h"
#include "Values.h"

/** Third-party plugins in the command system. They are added, moved and deleted like any
    device. Only their parameters differ, as there can be thousands, known by name only. */
namespace daw::commands
{
/** One parameter as a property that reads and writes the plugin's own display text. */
Result<PropertyInfo> findPluginProperty (const te::ExternalPlugin&, std::string_view name);

/** Name, maker and how many parameters it has, or why it isn't working. */
std::string describePlugin (const te::ExternalPlugin&);

/** For a plugin that has no instance: "Serum 2 isn't loaded; it may not be installed". */
std::string whyNotLoaded (const te::ExternalPlugin&);

/** What to say when a song is opened without some of its plugins. Empty if they are all there. */
std::string whatIsNotLoaded (const Project&);

/** Parameters whose names contain all of these words, with their values. */
std::string listPluginParameters (const te::ExternalPlugin&, std::string_view words);

/** Every installed plugin as the catalog wants it. Their ids are the engine's own. */
std::vector<library::SoundEntry> pluginSounds (te::Engine&);

struct DeviceOutput
{
    static constexpr std::string_view id = "device.output";
    static constexpr std::string_view doc = "Give one of a plugin's outputs a track of its own, to mix it apart: the snare of a drum machine, for example. "
                                             "Every plugin that has several lists them in read('d1'). Returns the track.";
    static constexpr std::string_view example = "snare = device.output(d1, 'Snare')";

    struct Args { DeviceRef device; std::string output; std::optional<TrackRef> on; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Plugin with several outputs"),
        arg ("output", &Args::output, "Name of the output or its number, from 2"),
        arg ("on",     &Args::on,     "Track that plays it; otherwise a new one below the plugin's")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PluginPresetLoad
{
    static constexpr std::string_view id = "plugin.preset";
    static constexpr std::string_view doc = "Give a plugin one of its programs or a preset that was saved for it. read('d1.presets') lists them.";
    static constexpr std::string_view example = "plugin.preset(d1, 'Warm Pad')";

    struct Args { DeviceRef device; std::string preset; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Plugin on a track"),
        arg ("preset", &Args::preset, "Name of the preset, or a part of it")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PluginPresetSave
{
    static constexpr std::string_view id = "plugin.savePreset";
    static constexpr std::string_view doc = "Save all settings of a plugin as a preset for it. Never replaces one, and undo doesn't delete it.";
    static constexpr std::string_view example = "plugin.savePreset(d1, 'My pad')";

    struct Args { DeviceRef device; std::string name; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Plugin on a track"),
        arg ("name",   &Args::name,   "Name for the preset")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The presets whose names contain all of these words, one on each line. */
std::string listPluginPresets (const te::ExternalPlugin&, std::string_view words);

void addPluginCommands (Registry&);

/** Makes a change of a plugin's settings undoable that has happened already, such as another sound that
    was chosen in its window. */
void recordPluginSettings (Transaction&, Ref device, juce::MemoryBlock before, juce::MemoryBlock after);
}
