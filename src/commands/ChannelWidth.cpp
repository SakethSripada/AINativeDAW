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
    auto* device = widthDeviceOn (project, channel);
    const auto* width = widthParameter (device);
    return width != nullptr && isActive (project, { Kind::device, Project::numberOf (device->state) }) ? (double) width->getCurrentExplicitValue() : plainWidth;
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

        // What a limiter on the master keeps down would go up again behind it.
        if (channel.kind == Kind::master)
        {
            const te::Plugin* before = nullptr;
            for (auto* plugin : t.project.devicesOn (channel))
            {
                const auto* other = dynamic_cast<const devices::DevicePlugin*> (plugin);
                if (other != nullptr && other->type() != nullptr && other->type()->id == "limiter")
                {
                    DeviceMove::Args move { *added, {}, {} };
                    if (before != nullptr) move.after = DeviceRef { Project::numberOf (before->state) };
                    if (const auto moved = DeviceMove::run (t, move); ! moved) return moved.error();
                    break;
                }
                before = plugin;
            }
        }
    }

    const Ref ref { Kind::device, Project::numberOf (device->state) };
    if (! isActive (t.project, ref))
    {
        if (percent == plainWidth) return Ok {};
        const auto active = findProperty (t.project, ref, "active");
        if (! active) return active.error();
        if (auto status = setProperty (t, ref, *active, "on"); ! status) return status;
    }

    const auto width = findProperty (t.project, ref, "width");
    if (! width) return width.error();
    return setProperty (t, ref, *width, printNumber (percent, Unit::percent));
}
}
