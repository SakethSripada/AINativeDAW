#pragma once

#include "commands/Registry.h"
#include "dsp/Processor.h"

namespace daw::commands
{
struct DeviceAdd
{
    static constexpr std::string_view id = "device.add";
    static constexpr std::string_view doc = "Add an instrument or effect to a track, group or the master. help('devices') lists them. A reverb or delay on a track that others send to starts with mix=100%.";
    static constexpr std::string_view example = "k = track.add('Kick'); d = device.add(k, 'utility'); d.gain = -3dB";

    struct Args { ChannelRef on; DeviceTypeId type; std::optional<DeviceRef> after; std::optional<std::string> preset; };
    using Out = DeviceRef;

    static constexpr auto args = std::tuple {
        arg ("on",    &Args::on,    "Track, group or master"),
        arg ("type",  &Args::type,  "Which device"),
        arg ("after", &Args::after, "Device to put it behind; otherwise note effects go first, then instruments, then effects"),
        arg ("preset", &Args::preset, "Name of a preset to load, for a built-in device")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceSet
{
    static constexpr std::string_view id = "device.set";
    static constexpr std::string_view doc = "Change several settings of a device in one step: all of them, or none if one is wrong.";
    static constexpr std::string_view example = "k = track.add('Kick'); d = device.add(k, 'utility'); device.set(d, 'gain=-3dB; width=50%')";

    struct Args { DeviceRef device; std::string settings; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device",   &Args::device,   "Device to change"),
        arg ("settings", &Args::settings, "name=value; name=value. A value with a semicolon goes in quotes of the other kind")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** What device.add does, without a word about what is still to be set. It can also be told its place in the list. */
Result<DeviceRef> addDevice (Transaction&, const DeviceAdd::Args&, std::optional<int> place = {});

struct DeviceMove
{
    static constexpr std::string_view id = "device.move";
    static constexpr std::string_view doc = "Move a device within its chain or to another track.";
    static constexpr std::string_view example = "k = track.add('Kick'); a = device.add(k, 'utility'); b = device.add(k, 'utility'); device.move(a, after=b)";

    struct Args { DeviceRef device; std::optional<DeviceRef> after; std::optional<ChannelRef> on; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device to move"),
        arg ("after",  &Args::after,  "Put it behind this device, wherever that is"),
        arg ("on",     &Args::on,     "Put it first on this track, group or master. With neither, it goes first where it is")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceCopy
{
    static constexpr std::string_view id = "device.copy";
    static constexpr std::string_view doc = "Copy a device with its settings, behind the original or last on another track.";
    static constexpr std::string_view example = "k = track.add('Kick'); a = device.add(k, 'utility'); b = device.copy(a)";

    struct Args { DeviceRef device; std::optional<ChannelRef> on; };
    using Out = DeviceRef;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device to copy"),
        arg ("on",     &Args::on,     "Track, group or master for the copy")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceDelete
{
    static constexpr std::string_view id = "device.delete";
    static constexpr std::string_view doc = "Delete devices.";
    static constexpr std::string_view example = "k = track.add('Kick'); d = device.add(k, 'utility'); device.delete(d)";

    struct Args { std::vector<DeviceRef> devices; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("devices", &Args::devices, "Devices to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

/** How values with this unit are written and read. */
Unit toUnit (dsp::Unit);

/** For devices with many equal parts, like an equalizer's bands: true for b2.freq but not
    b1.freq. Lists leave these out, so they stay short. */
bool isRepeat (std::string_view property);

/** A parameter of a device or modulator as a property. */
PropertyInfo parameterProperty (Kind, const dsp::ParameterInfo&);

/** A device's own parameters as properties. */
std::vector<PropertyInfo> parameterProperties (const te::Plugin&);

/** The device with the settings that differ from their defaults. */
/** Off is what bypasses it. */
bool isActive (const Project&, Ref device);

std::string describeDevice (const Project&, Ref);

/** The list for "devices", the settings of one type, or a part of them: "wavetable osc1". Empty if the topic is none of these. */
std::string helpForDevice (const std::string& topic);

/** The devices that do what somebody calls "chorus" or "noise gate", one on each line with the setting that makes them do it. */
std::string devicesLike (const std::string& topic);

/** One line: "attack 0..100ms (5ms): Attack. Can't be moved". */
std::string helpForParameter (Kind, const dsp::ParameterInfo&, const std::string& whatFixedOnesCant);

void addDeviceCommands (Registry&);
}
