#include "Icons.h"
#include "ui/theme/LucidePaths.h"
#include <map>

namespace daw::ui
{
namespace
{
struct Source { const char* path; float grid; };

Source sourceOf (Icon icon)
{
    switch (icon)
    {
        case Icon::skipBack:        return { lucide::skipBack, 24 };
        case Icon::play:            return { lucide::play, 24 };
        case Icon::stop:            return { lucide::square, 24 };
        case Icon::record:          return { lucide::circle, 24 };
        case Icon::loop:            return { lucide::repeat, 24 };
        case Icon::undo:            return { lucide::undo, 24 };
        case Icon::redo:            return { lucide::redo, 24 };
        case Icon::search:          return { lucide::search, 24 };
        case Icon::chevronDown:     return { lucide::chevronDown, 24 };
        case Icon::chevronRight:    return { lucide::chevronRight, 24 };
        case Icon::chevronLeft:     return { lucide::chevronLeft, 24 };
        case Icon::folder:          return { lucide::folder, 24 };
        case Icon::waveform:        return { lucide::audioWaveform, 24 };
        case Icon::piano:           return { lucide::piano, 24 };
        case Icon::drum:            return { lucide::drum, 24 };
        case Icon::mic:             return { lucide::mic, 24 };
        case Icon::brush:           return { lucide::brush, 24 };
        case Icon::pencil:          return { lucide::pencil, 24 };
        case Icon::pointer:         return { lucide::pointer, 24 };
        case Icon::scissors:        return { lucide::scissors, 24 };
        case Icon::mute:            return { lucide::mute, 24 };
        case Icon::plus:            return { lucide::plus, 24 };
        case Icon::cross:           return { lucide::cross, 24 };
        case Icon::copy:            return { lucide::copy, 24 };
        case Icon::maximize:        return { lucide::maximize, 24 };
        case Icon::minimize:        return { lucide::minimize, 24 };
        case Icon::panelBottom:     return { lucide::panelBottom, 24 };
        case Icon::panelLeft:       return { lucide::panelLeft, 24 };
        case Icon::panelRight:      return { lucide::panelRight, 24 };
        case Icon::magnet:          return { lucide::magnet, 24 };
        case Icon::music:           return { lucide::music, 24 };
        case Icon::bin:             return { lucide::bin, 24 };
        case Icon::zoomIn:          return { lucide::zoomIn, 24 };
        case Icon::zoomOut:         return { lucide::zoomOut, 24 };
        case Icon::link:            return { lucide::link, 24 };
        case Icon::check:           return { lucide::check, 24 };
        case Icon::settings:        return { lucide::settings, 24 };
        case Icon::power:           return { lucide::power, 24 };
        case Icon::headphones:      return { lucide::headphones, 24 };
        case Icon::ellipsis:        return { lucide::ellipsis, 24 };
        case Icon::openWindow:      return { lucide::externalLink, 24 };
        case Icon::keyboard:        return { lucide::keyboardMusic, 24 };
        case Icon::package:         return { lucide::package, 24 };
        case Icon::cable:           return { lucide::cable, 24 };

        case Icon::library:         return { lucide::library, 24 };
        case Icon::star:            return { lucide::star, 24 };
        case Icon::heart:           return { lucide::heart, 24 };
        case Icon::history:         return { lucide::history, 24 };
        case Icon::plug:            return { lucide::plug, 24 };
        case Icon::audioFile:       return { lucide::fileHeadphone, 24 };
        case Icon::emptyTrack:      return { lucide::squareDashed, 24 };
        case Icon::pulse:           return { lucide::activity, 24 };
        case Icon::guitar:          return { lucide::guitar, 24 };
        case Icon::wind:            return { lucide::wind, 24 };
        case Icon::singer:          return { lucide::micVocal, 24 };
        case Icon::sparkles:        return { lucide::sparkles, 24 };
        case Icon::pause:           return { lucide::pause, 24 };
        case Icon::volume:          return { lucide::volume, 24 };

        case Icon::steps:           return { "M1.5 4.5h3v3h-3zM6.5 4.5h3v3h-3zM11.5 4.5h3v3h-3zM1.5 10.5h3M6.5 10.5h3M11.5 10.5h3", 16 };
        case Icon::notes:           return { "M1.5 4.5h5M8 8h6.5M4 11.5h5", 16 };
        case Icon::mixer:           return { "M3.5 2v12M8 2v12M12.5 2v12M2 9.5h3v1h-3zM6.5 4.5h3v1h-3zM11 7.5h3v1h-3z", 16 };
        case Icon::devices:         return { "M1.5 3.5h5v9h-5zM6.5 8h3M9.5 3.5h5v9h-5z", 16 };
        case Icon::arrange:         return { "M1.5 4h6M9.5 4h5M4 8h7M1.5 12h4M8 12h6.5", 16 };
        case Icon::metronome:       return { "M5.5 2.5h5l2.5 11H3zM8 10.5l4.5-6", 16 };
        case Icon::save:            return { "M2.5 2.5h8.5l2.5 2.5v8.5h-11zM5 2.5v3.5h5v-3.5M5 13.5v-4.5h6v4.5", 16 };
        case Icon::automation:      return { "M1.5 11.5h3l5-7h5M4 10h2v2h-2zM8.5 3.5h2v2h-2z", 16 };
        case Icon::bassWave:        return { "M1 8c1.2-6.5 3-6.5 4.7 0s3 6.5 4.7 0 2.9-6 4.6-1.5", 16 };
        case Icon::more:            return { "M3 5l3 3-3 3M8 5l3 3-3 3", 16 };
        case Icon::none:            break;
    }

    return { "", 16 };
}

const juce::Path& outlineOf (Icon icon, float size, bool filled)
{
    static std::map<std::tuple<Icon, float, bool>, juce::Path> cache;
    const auto [entry, isNew] = cache.try_emplace ({ icon, size, filled });
    auto& outline = entry->second;

    if (isNew)
    {
        const auto source = sourceOf (icon);
        auto path = juce::Drawable::parseSVGPath (source.path);
        path.applyTransform (juce::AffineTransform::scale (size / source.grid));

        const bool isRounded = source.grid > 16;
        const auto width = (size < 13.5f ? 1.15f : 1.3f) * (filled ? 0.75f : 1.0f);
        juce::PathStrokeType (width, isRounded ? juce::PathStrokeType::curved : juce::PathStrokeType::mitered,
                              isRounded ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt)
            .createStrokedPath (outline, path, {}, 4.0f);

        // Twice, because the inner edge of a stroke runs the other way round and would cancel a
        // path drawn once, which leaves a thin ring in the shape.
        if (filled) for (int i = 0; i < 2; ++i) outline.addPath (path);
        outline.setUsingNonZeroWinding (true);
    }

    return outline;
}
}

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, float size, bool filled)
{
    if (icon == Icon::none) return;
    const auto corner = area.getCentre() - juce::Point (size / 2.0f, size / 2.0f);
    g.fillPath (outlineOf (icon, size, filled), juce::AffineTransform::translation (corner));
}

void drawGlyph (juce::Graphics& g, const char* path, juce::Point<float> center, float size, float stroke)
{
    static std::map<std::tuple<const char*, float, float>, juce::Path> cache;
    const auto [entry, isNew] = cache.try_emplace ({ path, size, stroke });

    if (isNew)
    {
        auto shape = juce::Drawable::parseSVGPath (path);
        shape.applyTransform (juce::AffineTransform::scale (size / 24.0f));
        juce::PathStrokeType (stroke * size / 24.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (entry->second, shape, {}, 4.0f);
    }

    g.fillPath (entry->second, juce::AffineTransform::translation (center.x - size / 2.0f, center.y - size / 2.0f));
}

std::unique_ptr<juce::Drawable> iconDrawable (Icon icon, juce::Colour c)
{
    auto drawable = std::make_unique<juce::DrawablePath>();
    drawable->setPath (outlineOf (icon, 14.0f, false));
    drawable->setFill (c);
    return drawable;
}
}
