#pragma once

#include "commands/Registry.h"

/** The plugins on this computer. What these do is no part of a project, so there is nothing to undo. */
namespace daw::commands
{
struct PluginScan
{
    static constexpr std::string_view id = "plugin.scan";
    static constexpr std::string_view doc = "Look for new, updated and removed plugins while work goes on. read('plugins.scan') tells how far it is and what it found.";
    static constexpr std::string_view example = "plugin.scan()";

    struct Args { bool again = false, stop = false; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("again", &Args::again, "on examines every plugin again, also those that are known or blocked").optional(),
        arg ("stop",  &Args::stop,  "on ends a search that is running; what it has found stays").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PluginRetry
{
    static constexpr std::string_view id = "plugin.retry";
    static constexpr std::string_view doc = "Use a blocked plugin again. read('plugins.blocked') lists them and why. If it crashes again, it is blocked again.";
    static constexpr std::string_view example = "plugin.retry('Old Reverb')";

    struct Args { std::string name; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("name", &Args::name, "Its name or a part of it") };

    static Result<Out> run (Transaction&, const Args&);
};

struct PluginFolder
{
    static constexpr std::string_view id = "plugin.folder";
    static constexpr std::string_view doc = "Also look for plugins in this folder, or no longer. plugin.scan() then finds them.";
    static constexpr std::string_view example = "plugin.folder('/samples/plugins')";

    struct Args { std::string folder; bool use = true; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("folder", &Args::folder, "Whole path"),
        arg ("use", &Args::use, "off stops looking there").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceFavorite
{
    static constexpr std::string_view id = "device.favorite";
    static constexpr std::string_view doc = "Mark a device or plugin as a favorite of the user, or no longer. read('favorites') lists them.";
    static constexpr std::string_view example = "device.favorite('reverb')";

    struct Args { DeviceTypeId type; bool on = true; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("type", &Args::type, "Built-in device or installed plugin"),
        arg ("on",   &Args::on,   "off takes the mark away").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** Installed plugins that have all these words in their name, maker, kind or format. */
std::string listInstalledPlugins (te::Engine&, std::string_view words);

std::string listBlockedPlugins (te::Engine&);
std::string listFavorites (te::Engine&);

/** How far the search is, or what the last one found. */
std::string describePluginScan (te::Engine&);

void addPluginLibraryCommands (Registry&);
}
