#include "ChannelWidth.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"

namespace daw::commands
{
namespace
{
devices::DeviceParameter* widthParameter (te::Plugin* plugin)
{
    auto* device = dynamic_cast<devices::DevicePlugin*> (plugin);
    return device != nullptr && device->type() != nullptr && device->type()->id == "utility" ? device->parameter ("width") : nullptr;
}
}

te::Plugin* widthDeviceOn (const Project& project, Ref channel)
{
    te::Plugin* found = nullptr;
    for (auto* plugin : project.devicesOn (channel)) if (widthParameter (plugin) != nullptr) found = plugin;
    return found;
}

double widthOf (const Project& project, Ref channel)
{
    const auto* width = widthParameter (widthDeviceOn (project, channel));
    return width != nullptr ? (double) width->getCurrentExplicitValue() : plainWidth;
}

Status setWidth (Transaction& t, Ref channel, double percent)
{
    auto* device = widthDeviceOn (t.project, channel);

    if (device == nullptr)
    {
        if (percent == plainWidth) return Ok {};
        const auto added = DeviceAdd::run (t, { ChannelRef { channel }, DeviceTypeId { "utility" }, {}, {} });
        if (! added) return added.error();
        device = t.project.device (added->number);
    }

    const Ref ref { Kind::device, Project::numberOf (device->state) };
    const auto width = findProperty (t.project, ref, "width");
    if (! width) return width.error();
    return setProperty (t, ref, *width, printNumber (percent, Unit::percent));
}
}
