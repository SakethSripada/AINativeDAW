#pragma once

#include "commands/Registry.h"
#include "library/PresetText.h"

/** The macros and modulators of a preset: from its text into the project and back. Those on the
    same track that move something in a chain of devices belong to it. */
namespace daw::commands
{
struct DeviceChain
{
    Ref channel;
    std::vector<DeviceRef> devices;                     // in the order of Preset::deviceNames()
};

/** Creates what the preset holds. Every macro starts where the preset sounds as it was made. */
Status addModulation (Transaction&, const DeviceChain&, const presets::Preset&);

/** Takes away what moves the chain. A modulator that also moves something else only lets go of it. */
void removeModulation (Transaction&, const DeviceChain&);

/** Writes down what moves the chain. */
void readModulation (Transaction&, const DeviceChain&, presets::Preset&);

/** The setting with what macros add to it now, which is what a preset has to start from. */
std::string valueWithMacros (const Project&, Ref, const PropertyInfo&);
}
