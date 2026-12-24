#include "TrackColors.h"
#include "library/TrackPalette.h"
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
    static const auto palette = []
    {
        std::array<PaletteColor, 12> colors;
        std::ranges::transform (library::trackColors(), colors.begin(), [] (auto& c) { return PaletteColor { c.name, juce::Colour (c.argb) }; });
        return colors;
    }();

    return palette;
}

juce::Colour defaultTrackColor (int trackNumber)
{
    return juce::Colour (library::defaultTrackColor (trackNumber));
}
}
