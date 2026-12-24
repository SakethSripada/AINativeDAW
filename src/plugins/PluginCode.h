#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** The programs inside plugin files, for telling why one can't be loaded. */
namespace daw::plugins
{
/** The program for this system: the file itself, or the one in it if it is a bundle. It may not exist. */
juce::File codeOf (const juce::File& plugin);

/** The system's own words for why a library could not be opened just now, or nothing. */
juce::String systemError();

/** Why a format found nothing in a file, in words that go on from "could not be loaded: ". Loads it again to
    find out, so call this where the format has just tried to. */
juce::String whyNothingIn (juce::AudioPluginFormat&, const juce::String& fileOrId);
}
