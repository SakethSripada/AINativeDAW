#pragma once

#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "sampled/Packs.h"
#include "sampled/SfzText.h"

/** What scripts are told about a device besides its settings. */
namespace daw::commands
{
/** " plays A0 to C8". For a drum kit also which key is which drum. */
std::string rangeOf (const sampled::SfzSound&, bool isKit);

/** The same, read from the pack. Says what is wrong if it can't be read. */
std::string rangeOf (const sampled::Sound&);

/** Behind the settings of a device. For a recorded instrument the range of its sound and the names of its controls,
    or how to choose a sound if it has none. For a multiband device the splits, if they are used elsewhere than set. */
std::string describeUse (const devices::DevicePlugin&);

/** Adds a notice to the setting of a control when the device's sound has none with this number. */
PropertyInfo withNotice (PropertyInfo);
}
