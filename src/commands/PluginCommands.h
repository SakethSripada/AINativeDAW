#pragma once

#include "Properties.h"
#include "library/Catalog.h"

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

/** Parameters whose names contain all of these words, with their values. */
std::string listPluginParameters (const te::ExternalPlugin&, std::string_view words);

/** Every installed plugin as the catalog wants it. Their ids are the engine's own. */
std::vector<library::SoundEntry> pluginSounds (te::Engine&);

/** Installed plugins whose name or maker contains the text. */
std::string listInstalledPlugins (te::Engine&, std::string_view text);
}
