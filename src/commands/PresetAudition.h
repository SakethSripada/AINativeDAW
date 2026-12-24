#pragma once

#include "commands/PhraseFit.h"

/** Hearing a preset without using it. */
namespace daw::commands
{
/** Takes the audio as it is made. False if nobody wants more. */
using TakesAudio = std::function<bool (std::span<const float> left, std::span<const float> right)>;

/** How long auditionPreset() plays. */
double auditionSeconds (const presets::Preset&, const PhraseFit& = {});

/** A melody sung with an open vowel. */
StereoAudio sing (const Phrase&);

/** Plays an instrument's phrase, note effects with a plain synth, a voice through effects for voices, and a
    beat with chords through the others. Piece by piece, at
    PresetSound::sampleRate. Any thread. What modulators of the preset would move stands still. */
Status auditionPreset (const presets::Preset&, const TakesAudio&, const PhraseFit& = {});
}
