#pragma once

#include "ui/support/TimeAxis.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>

namespace daw::ui
{
/** Keeps what a canvas painted, at the resolution of the screen. When the canvas scrolls, its
    pixels are moved and only the strip that came into view is painted. Nothing about the canvas
    changes otherwise: whatever it marks with repaint() is painted again.

    For opaque canvases that draw at whole pixels, which are the same wherever the view is. */
class KeptPicture final : public juce::CachedComponentImage
{
public:
    /** Which part of its content the canvas shows. */
    struct Place { TimeAxis axis; int top = 0; bool operator== (const Place&) const = default; };

    /** The canvas becomes the owner, and opaque. */
    static KeptPicture& addTo (juce::Component& canvas, std::function<Place()>);

    /** Moves the picture to where the canvas is now, and returns by how much. Nothing if it has to
        be painted anew, because the scale differs or no pixel can stay. */
    std::optional<juce::Point<int>> follow();

    void paint (juce::Graphics&) override;
    bool invalidateAll() override;
    bool invalidate (const juce::Rectangle<int>&) override;
    void releaseResources() override            { picture = {}; }

private:
    KeptPicture (juce::Component& c, std::function<Place()> p) : canvas (c), placeNow (std::move (p)) {}

    juce::Component& canvas;
    std::function<Place()> placeNow;
    juce::Image picture;
    double scale = 1.0;                         // pixels of the screen for one of ours
    juce::Point<float> origin;                  // of the canvas after a whole pixel of the screen
    Place place;                                // that is in the picture
    bool isZooming = false;                     // the picture would be of no use for the next paint
    juce::RectangleList<int> stale;             // parts that have to be painted again

    juce::Rectangle<int> onScreen (juce::Rectangle<int>) const;
};
}
