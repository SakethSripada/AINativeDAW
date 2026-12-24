#pragma once

#include "commands/TrackSound.h"
#include "library/Catalog.h"

/** What becomes of a track's notes when it plays another sound. A melody stays as it is, but a drum has a key of its
    own in every kit, and many recordings have only some of the keys. */
namespace daw::commands
{
/** If all that the track plays is one drum, which is on its root, moves the hits and the root to where the new sound has
    that drum. The device is the one that plays it now. */
void moveHits (Transaction&, te::Track&, const std::optional<TrackSound>& before, const library::SoundEntry& now, te::Plugin& device);

/** Says how many notes the device has no sound for. */
void noticeUnheard (Transaction&, const te::Track&, const library::SoundEntry&, te::Plugin& device);

/** Changes the note that the track's notes have when they are written without one. */
void setRoot (Transaction&, te::Track&, std::optional<int> pitch);
}
