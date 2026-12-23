#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct SendAdd
{
    static constexpr std::string_view id = "send.add";
    static constexpr std::string_view doc = "Send part of a track's sound to another track as well, such as one with a reverb that several share.";
    static constexpr std::string_view example = "v = track.add('Vox'); r = track.add('Reverb'); device.add(r, 'reverb'); s = send.add(v, to=r, level=-12dB)";

    struct Args { TrackRef from, to; double level = 0; bool pre = false; };
    using Out = DeviceRef;

    static constexpr auto args = std::tuple {
        arg ("from",  &Args::from,  "Track or group to send from"),
        arg ("to",    &Args::to,    "Track or group to send to"),
        arg ("level", &Args::level, "How much; 0dB if left out").optional().range (-100, 6, Unit::decibels),
        arg ("pre",   &Args::pre,   "On sends the same amount wherever the track's fader is").optional()
    };

    /** A send is a device, so it can be changed, moved to another track and deleted like one. */
    static Result<Out> run (Transaction&, const Args&);
};

/** Puts a send on a track, before or after its fader. */
Status placeSend (Transaction&, te::AuxSendPlugin&, Ref channel, bool pre);

/** Level, target and pre for a send. */
std::vector<PropertyInfo> sendProperties();

/** "d9 t8 -12dB" for every send, or nothing. */
std::string describeSends (const Project&, Ref channel);

/** Deletes the sends that go to a track or anything in it. */
void removeSendsTo (Transaction&, const te::Track&);

void addSendCommands (Registry&);
}
