#pragma once

#include "commands/Transaction.h"

/** Changing the order of a whole song: clips, automation and sections together. */
namespace daw::commands
{
using notation::Ticks;

/** Part of the song as it is now, to be put behind the part before it. */
struct Piece
{
    Ticks from = 0, end = 0;
    Ticks silence = 0;              // added behind it
    bool isCopy = false;            // its clips and sections get new numbers
};

inline constexpr Ticks restOfSong = std::numeric_limits<Ticks>::max() / 4;

/** Makes the song consist of these pieces, in this order. A part that is in none of them goes,
    and one that is in several is copied. Clips are only cut where the parts on either side of
    the cut end up apart. */
Status rearrange (Transaction&, const std::vector<Piece>&);
}
