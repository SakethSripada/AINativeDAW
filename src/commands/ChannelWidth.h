#pragma once

#include "commands/Transaction.h"

/** The stereo width of a channel, which its Utility device sets. */
namespace daw::commands
{
inline constexpr double plainWidth = 100.0;

/** The channel's last Utility, or null. */
te::Plugin* widthDeviceOn (const Project&, Ref channel);

/** In percent: 0 is mono, 100 leaves the sound as it is. */
double widthOf (const Project&, Ref channel);

/** Adds a Utility behind the other devices if there is none and the width isn't plain. */
Status setWidth (Transaction&, Ref channel, double percent);
}
