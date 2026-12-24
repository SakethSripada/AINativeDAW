#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct DeviceCompare
{
    static constexpr std::string_view id = "device.compare";
    static constexpr std::string_view doc = "Switch a built-in device between two states, A and B, to compare them. Each keeps its own settings; the first time, B starts as a copy of A. "
                                             "With copy=true the other state takes over what is set now instead, and nothing is switched.";
    static constexpr std::string_view example = "k = track.add('Kick'); d = device.add(k, 'compressor'); device.compare(d, 'B'); d.threshold = -30dB; device.compare(d, 'A')";

    struct Args { DeviceRef device; std::string to; bool copy = false; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "Device to switch"),
        arg ("to",     &Args::to,     "A or B"),
        arg ("copy",   &Args::copy,   "Copy what is set now to that state, and stay in this one").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The state that a device is in, 'A' or 'B'. */
char comparedState (const te::Plugin&);

void addCompareCommand (Registry&);
}
