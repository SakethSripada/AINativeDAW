#pragma once

#include "commands/DeviceCommands.h"
#include "ui/support/Workspace.h"

/** What can be done to the devices of a chain, for every view that shows one. */
namespace daw::ui
{
/** Adds a device and shows it, or for an instrument the editor to play it from. It goes behind `after`, or if that is 0 where it makes sense. */
void addDevice (Workspace&, int channel, const commands::DeviceTypeId&, int after = 0);

/** Moves a device, or a copy of it, to a place counted in the chain as it is shown now. */
void placeDevice (Workspace&, int device, int channel, int index, bool shouldCopy);

void copyDevice (Workspace&, int device);
void deleteDevice (Workspace&, int device);
void toggleDevice (Workspace&, int device);

/** Shows a plugin in its window, and a built-in device in the Devices editor. */
void openDevice (Workspace&, int device);

/** Boxes that ask for a name open beside the owner. */
void showDeviceMenu (Workspace&, int device, juce::Component* owner);

void askToSavePluginPreset (Workspace&, int device, juce::Component& owner);
void showPluginPresets (Workspace&, int device, juce::Component& owner);

/** The tracks that a device can listen to in place of its own input. */
void showListenMenu (Workspace&, int device);

/** Saves what a built-in device is set to, and asks first if that takes the place of a preset of the user's. */
void savePreset (Workspace&, int device, const juce::String& name, std::function<void()> onFailed = {});

/** Asks for the name first, and again if it can't be saved under that one. */
void askToSavePreset (Workspace&, int device, juce::Component& owner, const juce::String& name = {});

/** What a slot or header calls the device: a plugin that isn't there has its name in brackets. */
juce::String displayName (const DeviceItem&);
}
