#pragma once

#include "commands/PresetSound.h"
#include "sampled/PackWriter.h"

namespace daw::tools
{
/** A 24-bit WAV file. */
std::string wavOf (const commands::StereoAudio&);

/** Drums, effect sounds and loops made with the application's own instruments, for people who have no samples yet, and a
    kit that plays the drums. */
Status writeStarters (const std::filesystem::path& packs);
}
