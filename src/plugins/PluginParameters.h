#pragma once

#include "base/Result.h"
#include <tracktion_engine/tracktion_engine.h>

/** The parameters of a loaded third-party plugin, by name and in its own words. */
namespace daw::plugins
{
namespace te = tracktion;

/** By name, ignoring case, or by the plugin's own id. When several share a name, the later
    ones are "Name (2)", "Name (3)". Null if there is no such parameter. */
te::AutomatableParameter* findParameter (const te::ExternalPlugin&, std::string_view name);

/** True for the engine's own two, which say how much of the plugin and of its input is heard. */
bool isEngines (const te::ExternalPlugin&, const te::AutomatableParameter*);

/** The plugin's own side of a parameter. Null if it isn't loaded, or no longer has it. */
juce::AudioProcessorParameter* parameterInPlugin (const te::ExternalPlugin&, const te::AutomatableParameter&);

/** Makes what the plugin has now the values that were set, after it was given other settings. */
void takeValues (const te::ExternalPlugin&);

/** The value as the plugin displays it: "800 Hz", "Saw". */
std::string displayedValue (const te::ExternalPlugin&, const te::AutomatableParameter&);

/** What it would display at a position from 0 to 1. */
std::string displayedValue (const te::ExternalPlugin&, const te::AutomatableParameter&, float position);

/** The position from 0 to 1 at which the plugin would display this text. "@0.42" is a
    position itself. Numbers without a unit are taken in the plugin's own unit. */
Result<float> positionFor (const te::ExternalPlugin&, const te::AutomatableParameter&, std::string_view text);

/** For searches: every parameter whose name contains all of these words. */
std::vector<te::AutomatableParameter*> searchParameters (const te::ExternalPlugin&, std::string_view words);
}
