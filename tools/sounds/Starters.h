#pragma once

#include "commands/PresetSound.h"
#include "sampled/PackWriter.h"

namespace daw::tools
{
/** A 24-bit WAV file. */
std::string wavOf (const commands::StereoAudio&);

/** Drum hits and loops made with the application's own devices, for people who have no samples yet:
    WAV files, and a kit that plays the hits. */
Status writeStarters (const std::filesystem::path& packs);
}
