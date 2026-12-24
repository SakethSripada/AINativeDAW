#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** The kinds of plugin files that can be used here. */
namespace daw::plugins
{
/** Every format, the preferred one first: of a product that is installed in several, that one is used. */
const juce::StringArray& formatNames();

/** Null for a format that this system doesn't have. */
std::unique_ptr<juce::AudioPluginFormat> createFormat (const juce::String& name);

/** Lets an LV2 format know the kinds of plugins, or it takes every instrument for an effect. JUCE has the files
    that say so, but reads them too late unless the system has them as well. Does nothing to other formats. */
void readLv2Kinds (juce::AudioPluginFormat&);

/** Keeps the code of every LV2 plugin that is in use until the program ends. Some leave a thread behind that
    crashes if the code goes away with their last instance. */
void keepLv2CodeLoaded();

/** The place in formatNames(), or behind all of them. */
int preferenceOf (const juce::String& format);
}
