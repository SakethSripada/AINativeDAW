#pragma once

#include "library/PresetText.h"

/** What lists have to know about a preset without playing it. */
namespace daw::presets
{
/** True if there is an instrument in it, also behind note effects. */
bool playsNotes (const Preset&);

/** True if there are only note effects in it. */
bool isForNotes (const Preset&);

/** The recorded sounds it plays, by their ids. */
std::vector<std::string> recordingsOf (const Preset&);

/** Why the first of them that isn't installed can't be played. Empty if everything is there. */
std::string missingSound (const Preset&);

/** True for an instrument that is silent until it is given a sample or a recorded sound. */
bool needsSound (std::string_view device);
}
