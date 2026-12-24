#include "PlayTiles.h"
#include "dsp/devices/sampler/SamplerParameters.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using dsp::sampler::LoopMode;
using dsp::sampler::PlayMode;

namespace
{
struct Tile { const char* name; const char* help; const char* glyph; };
constexpr std::array<Tile, PlayTiles::numWays> tiles { {
    { "One-shot", "Each note plays the sample to its end", "M3 19 5 5l16 14" },
    { "Keys", "It sounds for as long as a key is held", "M3 5h18v14H3zM9 5v14M15 5v14" },
    { "Loop", "It goes around while a key is held", "M7 7h10a5 5 0 0 1 0 10H7a5 5 0 0 1 0-10M12 4l3 3-3 3" } } };
}

juce::Rectangle<int> PlayTiles::areaOf (int way) const
{
    constexpr int gap = 6;
    const int step = getWidth() + gap;
    return juce::Rectangle<int>::leftTopRightBottom (way * step / numWays, 0, (way + 1) * step / numWays - gap, getHeight());
}

int PlayTiles::wayAt (juce::Point<int> p) const
{
    for (int i = 0; i < numWays; ++i) if (areaOf (i).contains (p)) return i;
    return -1;
}

void PlayTiles::refresh()
{
    const auto mode = (PlayMode) device.choice ("mode");
    const bool isLooped = device.choice ("loopMode") != (int) LoopMode::off;
    const int now = mode == PlayMode::oneShot && ! isLooped ? oneShot : mode != PlayMode::gate ? -1 : isLooped ? loop : keys;
    if (std::exchange (shown, now) != now) repaint();
}

void PlayTiles::paint (juce::Graphics& g)
{
    for (int i = 0; i < numWays; ++i)
    {
        const auto& tile = tiles[(std::size_t) i];
        const auto area = areaOf (i);
        const bool isChosen = i == shown;
        if (isChosen) drawRaised (g, area.toFloat(), device.look().face(), size::radiusControl);
        else          drawSunk (g, area.toFloat(), size::radiusControl, i == hovered ? color::wellHover : color::well);
        g.setColour (isChosen ? color::ink : i == hovered ? color::text : color::text2);
        drawGlyph (g, tile.glyph, { (float) area.getCentreX(), (float) area.getY() + 0.40f * (float) area.getHeight() }, 26.0f, 1.7f);
        drawText (g, tile.name, isChosen ? TextStyle::smallStrong : TextStyle::small, area.withTop (area.getBottom() - 24).reduced (4, 0), juce::Justification::centred);
    }
}

void PlayTiles::mouseMove (const juce::MouseEvent& e)
{
    if (const int now = wayAt (e.getPosition()); std::exchange (hovered, now) != now) repaint();
}

void PlayTiles::mouseDown (const juce::MouseEvent& e)
{
    const int way = wayAt (e.getPosition());
    if (way < 0 || way == shown || e.mods.isPopupMenu()) return;
    device.set ({ { "mode", (double) (way == oneShot ? PlayMode::oneShot : PlayMode::gate) }, { "loopMode", (double) (way == loop ? LoopMode::forward : LoopMode::off) } },
                "Play " + juce::String (tiles[(std::size_t) way].name));
}

Hint PlayTiles::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int way = wayAt (p);
    if (way < 0) return {};
    return { tiles[(std::size_t) way].name, { { "Click", tiles[(std::size_t) way].help } } };
}
}
