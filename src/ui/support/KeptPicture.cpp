#include "KeptPicture.h"
#include "ui/theme/PixelGrid.h"

namespace daw::ui
{
KeptPicture& KeptPicture::addTo (juce::Component& canvas, std::function<Place()> placeNow)
{
    canvas.setOpaque (true);
    auto* made = new KeptPicture (canvas, std::move (placeNow));
    canvas.setCachedComponentImage (made);
    return *made;
}

bool KeptPicture::invalidateAll()
{
    stale = canvas.getLocalBounds();
    return true;
}

bool KeptPicture::invalidate (const juce::Rectangle<int>& area)
{
    stale.add (area.getIntersection (canvas.getLocalBounds()));
    return true;
}

/** Whole pixels of the screen, also where ours aren't, so that no seam shows. */
juce::Rectangle<int> KeptPicture::onScreen (juce::Rectangle<int> area) const
{
    return (area.toDouble() * scale + origin.toDouble()).getSmallestIntegerContainer().getIntersection (picture.getBounds());
}

std::optional<juce::Point<int>> KeptPicture::follow()
{
    const auto now = placeNow();
    const auto before = std::exchange (place, now);
    if (before.axis.ticksPerPixel != now.axis.ticksPerPixel) isZooming = true;
    const auto area = canvas.getLocalBounds();
    const double across = (before.axis.origin - now.axis.origin) / now.axis.ticksPerPixel;
    const juce::Point<int> by (juce::roundToInt (across), before.top - now.top), byOnScreen (juce::roundToInt (by.x * scale), juce::roundToInt (by.y * scale));

    const bool isWhole = before.axis.ticksPerPixel == now.axis.ticksPerPixel && std::abs (across - by.x) < 0.001
                          && std::abs (byOnScreen.x - by.x * scale) < 0.001 && std::abs (byOnScreen.y - by.y * scale) < 0.001;

    if (picture.isNull() || ! isWhole || ! area.translated (by.x, by.y).intersects (area))
    {
        canvas.repaint();
        return {};
    }

    if (by.isOrigin()) return by;
    const auto kept = onScreen (area.translated (by.x, by.y).getIntersection (area));
    picture.moveImageSection (kept.getX(), kept.getY(), kept.getX() - byOnScreen.x, kept.getY() - byOnScreen.y, kept.getWidth(), kept.getHeight());

    // What comes into view, and what floats over the content instead of moving with it.
    stale.offsetAll (by.x, by.y);
    juce::RectangleList<int> strips (area);
    strips.subtract (area.translated (by.x, by.y));
    stale.add (strips);
    for (auto* child : canvas.getChildren())
        if (child->isVisible()) { stale.add (child->getBounds()); stale.add (child->getBounds().translated (by.x, by.y)); }
    stale.clipTo (area);

    // The screen shows all of it elsewhere now, although only a little has to be painted.
    if (auto* parent = canvas.getParentComponent()) parent->repaint (canvas.getBounds());
    return by;
}

void KeptPicture::paint (juce::Graphics& g)
{
    const auto area = canvas.getLocalBounds();

    // At another scale all of it is new, and in the middle of a zoom so will be the next one. It is
    // painted straight to the screen, and into the picture once it stands still.
    if (std::exchange (isZooming, false) && stale.containsRectangle (area)) return canvas.paintEntireComponent (g, true);

    const PixelGrid grid (g);
    const double wanted = grid.scale();
    const int width = juce::jmax (1, (int) std::ceil (area.getWidth() * wanted + grid.origin().x)), height = juce::jmax (1, (int) std::ceil (area.getHeight() * wanted + grid.origin().y));

    if (picture.isNull() || picture.getWidth() != width || picture.getHeight() != height || wanted != scale || grid.origin() != origin)
    {
        scale = wanted;
        origin = grid.origin();
        picture = juce::Image (juce::Image::RGB, width, height, false, *g.getInternalContext().getPreferredImageTypeForTemporaryImages());
        stale = area;
    }

    if (std::exchange (place, placeNow()) != place) stale = area;           // it was moved without following

    // Many small parts cost more than one that holds them all.
    if (stale.getNumRectangles() > 8) stale = stale.getBounds();

    for (auto& part : stale)
    {
        juce::Graphics into (picture);
        if (! into.reduceClipRegion (onScreen (part))) continue;
        into.addTransform (juce::AffineTransform::scale ((float) scale).translated (origin));
        canvas.paintEntireComponent (into, true);
    }

    stale.clear();
    g.setOpacity (1.0f);
    g.drawImageTransformed (picture, juce::AffineTransform::translation (-origin).scaled ((float) (1.0 / scale)), false);
}
}
