#pragma once

#include "library/PresetText.h"
#include "library/SoundName.h"
#include "sampled/Packs.h"
#include <span>
#include <string_view>

/** How a musician sorts sounds, whatever makes them: a preset of a synth, a recording or a plugin. */
namespace daw::library
{
struct SoundKind
{
    std::string_view id, title;                         // "keys", "Keys"
};

/** In the order in which lists have them. The last one is for what changes a sound rather than makes one. */
std::span<const SoundKind> soundKinds();
inline constexpr std::string_view effectKind = "effects";

struct SoundPlace
{
    std::string kind, second;                           // "keys", "electric piano"; the second can be empty
    std::string track;                                  // what a track that plays it is called: "Electric piano"
};

SoundPlace placeOf (const presets::Preset&);

/** What a sample is by its name and that of its folder. The kind is empty if they don't say it, and then a track
    is called after the file. */
SoundPlace placeOfSample (const juce::File&);

/** What plays a recorded sound as it is, sorted by its pack's words. */
presets::Preset presetFor (const sampled::Sound&);
}
