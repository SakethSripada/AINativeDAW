#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace daw::plugins
{
/** What a plugin is for, in the words of our own device list. Plugins say it in many ways: "Fx|Dynamics",
    "audio-effect|compressor|mono", "Synth". */
enum class PluginKind { instrument, sampler, drums, noteEffect, equalizer, dynamics, reverb, delay, distortion, modulation, filter, pitch, stereo, analyzer, tool, other };

PluginKind kindOf (const juce::PluginDescription&);

/** "Dynamics". */
juce::String nameOf (PluginKind);

/** In the order in which lists show them. */
const std::vector<PluginKind>& allPluginKinds();
}
