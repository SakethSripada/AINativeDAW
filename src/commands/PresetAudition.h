#pragma once

#include "commands/PresetSound.h"

/** Hearing a preset without using it. */
namespace daw::commands
{
/** Takes the audio as it is made. False if nobody wants more. */
using TakesAudio = std::function<bool (std::span<const float> left, std::span<const float> right)>;

/** How long auditionPreset() plays. */
double auditionSeconds (const presets::Preset&);

/** Plays an instrument's phrase, or for an effect a beat with chords through it, piece by piece. At
    PresetSound::sampleRate. Any thread. What modulators of the preset would move stands still. */
Status auditionPreset (const presets::Preset&, const TakesAudio&);
}
