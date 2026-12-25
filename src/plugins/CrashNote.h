#pragma once

#include <juce_core/juce_core.h>

/** Names the plugin whose code this program was in when it crashed, whichever thread that was on and whether the
    plugin played, showed its window or did something of its own. A LoadGuard does the same for a plugin that is loaded. */
namespace daw::plugins::crashnote
{
/** From now on a crash inside a plugin leaves a note in this folder. The system's own report is made as before. */
void watch (const juce::File& folder);

/** The program files of plugins that earlier runs crashed in. Each is only told once. */
juce::StringArray take (const juce::File& folder);

/** The bundle or file of the plugin that a program file belongs to, or nothing: /x/Name.vst3 for /x/Name.vst3/Contents/... */
juce::String pluginOf (const juce::String& programFile);
}
