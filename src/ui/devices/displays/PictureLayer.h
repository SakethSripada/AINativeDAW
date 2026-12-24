#pragma once

#include "ui/theme/ImageCache.h"

namespace daw::ui
{
/** A view that keeps pictures, which it frees while it can't be seen. */
struct KeepsPictures
{
    virtual ~KeepsPictures() = default;
    virtual void release() = 0;
};

/** A part of a drawing that rarely changes, kept as a picture by the view that draws it, because copying is
    quicker than drawing glass, a grid and labels anew. Unlike what is in ImageCache it goes with its view. */
class PictureLayer
{
public:
    /** To be drawn again the next time. */
    void invalidate()                   { isStale = true; }
    /** Frees the memory, for a view that can't be seen just now. */
    void release()                      { picture = {}; }

    /** `draw (Graphics&)` paints the area, whose corner is its origin. If `isOpaque`, it has to paint every pixel. */
    template <class Draw>
    void paint (juce::Graphics& g, juce::Rectangle<int> area, bool isOpaque, Draw&& draw)
    {
        const PixelGrid grid (g);
        const auto place = grid.snapped (area.toFloat());
        const int width = grid.count (place.getWidth()), height = grid.count (place.getHeight());
        if (width <= 0 || height <= 0) return;

        if (isStale || picture.getWidth() != width || picture.getHeight() != height || scale != grid.scale())
        {
            scale = grid.scale();
            isStale = false;
            picture = ImageCache::blank (g, width, height, isOpaque);
            juce::Graphics into (picture);
            into.addTransform (juce::AffineTransform::scale (scale));
            draw (into);
        }

        copyImage (g, grid, picture, place.getPosition());
    }

private:
    juce::Image picture;
    float scale = 0.0f;
    bool isStale = true;
};
}
