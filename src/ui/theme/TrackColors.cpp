#include "TrackColors.h"
#include <map>

namespace daw::ui
{
const TrackColors& TrackColors::of (juce::Colour base)
{
    static std::map<juce::uint32, TrackColors> cache;
    const auto [entry, isNew] = cache.try_emplace (base.getARGB());
    auto& c = entry->second;

    if (isNew)
    {
        c.base = base;
        c.hover = base.interpolatedWith (juce::Colours::white, 0.14f);
        c.selected = base.interpolatedWith (juce::Colours::white, 0.60f);
        c.tint = base.interpolatedWith (color::panel, 0.62f);

        c.body = base.interpolatedWith (color::canvas, 0.55f);
        c.bodySelected = base.interpolatedWith (color::canvas, 0.36f);
        c.mark = base.interpolatedWith (juce::Colours::white, 0.32f);
        c.markSelected = base.interpolatedWith (juce::Colours::white, 0.55f);

        for (std::size_t i = 0; i < c.velocity.size(); ++i)
            c.velocity[i] = base.interpolatedWith (juce::Colour (0xff1d1f21), 0.62f * (1.0f - (float) i / (float) (c.velocity.size() - 1)));
    }

    return c;
}

const std::array<PaletteColor, 12>& trackPalette()
{
    static const std::array<PaletteColor, 12> palette {{
        { "Brick", juce::Colour (0xffdb6f5e) },  { "Lagoon", juce::Colour (0xff62b0c4) }, { "Ochre", juce::Colour (0xffd8b353) },
        { "Peri", juce::Colour (0xff9294dc) },   { "Fern", juce::Colour (0xff80b46c) },   { "Rose", juce::Colour (0xffdc86a7) },
        { "Steel", juce::Colour (0xff719fd6) },  { "Apricot", juce::Colour (0xffe2965c) }, { "Orchid", juce::Colour (0xffbb87cb) },
        { "Olive", juce::Colour (0xffabb65a) },  { "Sand", juce::Colour (0xffc2b196) },   { "Slate", juce::Colour (0xff96a3ae) }
    }};

    return palette;
}

juce::Colour defaultTrackColor (int trackNumber)
{
    const auto& palette = trackPalette();
    return palette[(std::size_t) juce::jmax (0, trackNumber - 1) % palette.size()].color;
}
}
