#pragma once

#include "base/Result.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::plugins
{
namespace te = tracktion;

/** A sound that a plugin has or that was saved for it: one of its own programs, or a file. */
struct PluginPreset
{
    juce::String name;
    int program = -1;                                   // or a file
    juce::File file {};
};

/** False for "Program 12" and the like, which many plugins have 128 of because they answer to MIDI programs. */
bool saysWhatItIs (const juce::String& programName);

/** The files in the folders that its format sets aside for them and those saved here, then its programs, if they have names. */
std::vector<PluginPreset> presetsOf (const te::ExternalPlugin&);

/** By name, or a part of it that fits only one. */
Result<PluginPreset> findPreset (const te::ExternalPlugin&, std::string_view name);

/** The plugin has its settings afterward. Nothing is recorded for undo. */
Status loadPreset (te::ExternalPlugin&, const PluginPreset&);

/** VST3 plugins get files that other programs can read too. Fails if there is one with this name. */
Status savePreset (te::ExternalPlugin&, const juce::String& name);
}
