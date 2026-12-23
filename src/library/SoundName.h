#pragma once

#include "model/MusicalKey.h"
#include <string>
#include <vector>

/** Reading what a sound is from its name and the folders it is in, which is how packs of
    samples say it. */
namespace daw::library
{
struct SoundFacts
{
    std::string type;                       // one of soundTypes(), or empty
    std::optional<double> tempo;            // beats per minute
    std::optional<MusicalKey> key;
    bool isLoop = false;
};

struct SoundType { const char* id; const char* plural; };

/** Every type that is recognised, in the order they are shown. */
const std::vector<SoundType>& soundTypes();

/** The path starts at the folder that the user added, without the file's extension. What the
    name says counts more than what the folders say. */
SoundFacts factsFrom (const juce::String& path);
}
