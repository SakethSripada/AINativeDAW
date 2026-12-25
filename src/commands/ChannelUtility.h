#pragma once

#include "commands/Transaction.h"

/** What the Utility device of a channel sets for it: its stereo width, and how much later it plays. */
namespace daw::commands
{
enum class UtilitySetting { width, delay };

/** Of the channel's last Utility. In percent, where 0 is mono and 100 leaves the sound as it is, or in milliseconds. */
double utilityValue (const Project&, Ref channel, UtilitySetting);

/** Adds a Utility behind the other devices if there is none and the value changes anything. */
Status setUtilityValue (Transaction&, Ref channel, UtilitySetting, double);
}
