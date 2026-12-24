#include "TrackPalette.h"
#include <algorithm>

namespace daw::library
{
namespace
{
constexpr std::array<TrackColor, 12> palette {{
    { "Brick", 0xffdb6f5e }, { "Lagoon", 0xff62b0c4 }, { "Ochre", 0xffd8b353 }, { "Peri", 0xff9294dc }, { "Fern", 0xff80b46c }, { "Rose", 0xffdc86a7 },
    { "Steel", 0xff719fd6 }, { "Apricot", 0xffe2965c }, { "Orchid", 0xffbb87cb }, { "Olive", 0xffabb65a }, { "Sand", 0xffc2b196 }, { "Slate", 0xff96a3ae }
}};

struct Home { std::string_view kind, color; };
constexpr Home homes[]
{
    { "drums", "Brick" }, { "bass", "Steel" }, { "keys", "Ochre" }, { "synth", "Orchid" }, { "strings", "Fern" }, { "brass", "Apricot" }, { "voice", "Rose" }, { "textures", "Lagoon" }
};
}

const std::array<TrackColor, 12>& trackColors()         { return palette; }

std::uint32_t defaultTrackColor (int trackNumber)       { return palette[(std::size_t) std::max (0, trackNumber - 1) % palette.size()].argb; }

std::uint32_t colorForSound (std::string_view kind, std::span<const std::uint32_t> beside, std::span<const std::uint32_t> all)
{
    const auto* home = std::ranges::find (homes, kind, &Home::kind);
    if (home != std::end (homes))
    {
        const auto color = std::ranges::find (palette, home->color, [] (auto& c) { return std::string_view (c.name); })->argb;
        if (std::ranges::count (beside, color) == 0 && std::ranges::count (all, color) < 2) return color;
    }

    // Of those used least, one that isn't right beside it either.
    return std::ranges::min_element (palette, {}, [&] (auto& c) { return std::pair (std::ranges::count (beside, c.argb), std::ranges::count (all, c.argb)); })->argb;
}
}
