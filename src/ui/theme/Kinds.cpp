#include "Kinds.h"
#include "ui/theme/Theme.h"
#include <algorithm>
#include <array>

namespace daw::ui
{
std::span<const KindLook> kindLooks()
{
    // Colors of the track palette, so that a track in the color of its kind looks chosen from there.
    static const std::array<KindLook, 8> kinds {{
        { "drums",    "Drums",               juce::Colour (0xffdb6f5e), Icon::swatch },
        { "bass",     "Bass",                juce::Colour (0xff62b0c4), Icon::swatch },
        { "keys",     "Keys",                juce::Colour (0xffd8b353), Icon::swatch },
        { "synth",    "Synth",               juce::Colour (0xff9294dc), Icon::swatch },
        { "strings",  "Guitar and strings",  juce::Colour (0xff80b46c), Icon::swatch },
        { "brass",    "Brass and winds",     juce::Colour (0xffe2965c), Icon::swatch },
        { "voice",    "Voice and choir",     juce::Colour (0xffdc86a7), Icon::swatch },
        { "textures", "Textures and FX",     juce::Colour (0xffbb87cb), Icon::swatch }
    }};

    return kinds;
}

std::span<const KindLook> placeLooks()
{
    static const std::array<KindLook, 6> places {{
        { "favorites", "Favorites",   juce::Colour (0xffd8b353), Icon::star },
        { "recent",    "Recent",      color::text2,              Icon::history },
        { "plugins",   "Plugins",     color::text2,              Icon::plug },
        { "audio",     "Audio file",  color::text2,              Icon::audioFile },
        { "empty",     "Empty track", color::text2,              Icon::emptyTrack },
        { "record",    "Record",      color::record,             Icon::mic }
    }};

    return places;
}

const KindLook& kindLook (std::string_view id)
{
    static const KindLook unknown { "", "", color::text2, Icon::swatch };
    for (const auto list : { kindLooks(), placeLooks() })
        if (const auto found = std::ranges::find (list, id, &KindLook::id); found != list.end()) return *found;
    return unknown;
}
}
