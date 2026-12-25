#include "ChannelUtility.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"

namespace daw::commands
{
namespace
{
struct SettingInfo { const char* id; double plain; Unit unit; };

constexpr SettingInfo infoOf (UtilitySetting s)
{
    return s == UtilitySetting::width ? SettingInfo { "width", 100, Unit::percent } : SettingInfo { "delay", 0, Unit::milliseconds };
}

devices::DevicePlugin* asUtility (te::Plugin* plugin)
{
    auto* device = dynamic_cast<devices::DevicePlugin*> (plugin);
    return device != nullptr && device->type() != nullptr && device->type()->id == "utility" ? device : nullptr;
}

devices::DevicePlugin* utilityOn (const Project& project, Ref channel)
{
    devices::DevicePlugin* found = nullptr;
    for (auto* plugin : project.devicesOn (channel)) if (auto* utility = asUtility (plugin)) found = utility;
    return found;
}
}

double utilityValue (const Project& project, Ref channel, UtilitySetting setting)
{
    auto* device = utilityOn (project, channel);
    const bool counts = device != nullptr && isActive (project, { Kind::device, Project::numberOf (device->state) });
    return counts ? (double) device->parameter (infoOf (setting).id)->getCurrentExplicitValue() : infoOf (setting).plain;
}

Status setUtilityValue (Transaction& t, Ref channel, UtilitySetting setting, double value)
{
    const auto info = infoOf (setting);
    auto* device = utilityOn (t.project, channel);

    if (device == nullptr)
    {
        if (value == info.plain) return Ok {};
        const auto added = DeviceAdd::run (t, { ChannelRef { channel }, DeviceTypeId { "utility" }, {}, {} });
        if (! added) return added.error();
        device = asUtility (t.project.device (added->number));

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
        if (value == info.plain) return Ok {};
        const auto active = findProperty (t.project, ref, "active");
        if (! active) return active.error();
        if (auto status = setProperty (t, ref, *active, "on"); ! status) return status;
    }

    const auto property = findProperty (t.project, ref, info.id);
    if (! property) return property.error();
    return setProperty (t, ref, *property, printNumber (value, info.unit));
}
}
