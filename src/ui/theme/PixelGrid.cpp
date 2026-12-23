#include "PixelGrid.h"

namespace daw::ui
{
PixelGrid::PixelGrid (juce::Graphics& g) : pixels (g.getInternalContext().getPhysicalPixelScaleFactor())
{
    thickness = juce::jmax (1.0f, std::ceil (pixels - 0.5f)) / pixels;

    // Views lie on whole coordinates, so only a fractional density can put them between pixels.
    if (std::abs (pixels - std::round (pixels)) < 0.001f) return;

    // A context tells its density but not its origin. The clip always ends on whole pixels of
    // the screen, though, so its corner measured in very small units gives the fraction.
    constexpr float units = 4096.0f;
    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (1.0f / units));
    const auto corner = g.getClipBounds().getPosition().toFloat() * (pixels / units);
    originX = std::ceil (corner.x) - corner.x;
    originY = std::ceil (corner.y) - corner.y;
}
}
