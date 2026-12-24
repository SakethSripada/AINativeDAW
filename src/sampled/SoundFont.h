#pragma once

#include "sampled/PackWriter.h"

namespace daw::sampled
{
/** Makes sounds of the presets in an SF2 or SF3 file and adds them to a pack: the samples as they are, and an
    SFZ file for each preset. What the format can say and SFZ can't, such as a modulator that isn't
    one of the usual ones, is left out. The file may come from anyone; what is wrong in it is refused.
    Gives the number of sounds. */
Result<int> addSoundFont (PackWriter&, const std::filesystem::path& file);
}
