#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

/** The colors of tracks. The interface shows them, and sound.add gives them out. */
namespace daw::library
{
struct TrackColor { const char* name; std::uint32_t argb; };

/** In the order that tracks without a color of their own take them. */
const std::array<TrackColor, 12>& trackColors();

/** The color of a track that hasn't been given one. */
std::uint32_t defaultTrackColor (int trackNumber);

/** For a new track with a sound of this kind: the home color of the kind, unless a track beside it has that or two
    have it already. Then it is the one that is used least. */
std::uint32_t colorForSound (std::string_view kind, std::span<const std::uint32_t> beside, std::span<const std::uint32_t> all);
}
