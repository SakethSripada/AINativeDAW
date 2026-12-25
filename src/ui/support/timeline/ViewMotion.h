#pragma once

#include "ui/support/Motion.h"
#include "ui/support/TimeAxis.h"
#include <optional>

namespace daw::ui
{
/** How time lies across a view, from its beginning. Evenly, unless a view has gaps, as steps do. */
struct TimeShape
{
    virtual ~TimeShape() = default;
    virtual double pixelOf (double tick, double ticksPerPixel) const    { return tick / ticksPerPixel; }
    virtual double tickAt (double pixel, double ticksPerPixel) const    { return pixel * ticksPerPixel; }
};

/** Moves the place that a view looks at. Everything that scrolls or zooms goes through here.

    A touchpad sends smooth motion and its own momentum, so the view follows it at once and counts
    fractions of a pixel. What is shown lies on whole pixels, except while zooming, when the time
    under the pointer must not move at all. A wheel, a key or a command gets a glide, which more of the same extend. */
class ViewMotion
{
public:
    /** The place belongs to the view. Setting it from elsewhere ends a glide. */
    ViewMotion (TimeAxis& a, double& y, double finestScale, double coarsestScale, const TimeShape& = evenly());
    static const TimeShape& evenly()                            { static const TimeShape shape; return shape; }

    double finest, coarsest;                                    // ticks per pixel
    double maxY = 0.0;

    /** Keeps the end of a content in view that has one. Songs and patterns can be scrolled past. */
    struct End { double tick = 0.0, margin = 0.0, width = 0.0; };       // the last two in pixels
    std::optional<End> end;

    void set (double origin, double ticksPerPixel, double y);
    void scrollBy (double dx, double dy, bool isSmooth);        // in pixels
    void zoomAround (double x, double factor, bool isSmooth);   // the time at this pixel stays there
    void travel (double origin, double ticksPerPixel, double y);

    bool step (double seconds);                                 // whether the view has another place now
    void stop();
    bool isMoving() const                                       { return origin.isMoving() || scale.isMoving() || height.isMoving(); }
    bool isZooming() const                                      { return scale.isMoving(); }

    /** Where a glide will end. */
    TimeAxis target() const                                     { return isMoving() ? TimeAxis { wantedScale, origin.target() } : axis; }
    double targetY() const                                      { return isMoving() ? height.target() : y; }

private:
    struct Anchor { double pixel, tick; };

    TimeAxis& axis;
    double& y;
    const TimeShape& shape;
    motion::Glide origin, scale, height;                        // the scale as a logarithm, so that every notch looks the same
    double wantedScale = 1.0;
    std::optional<Anchor> anchor;                               // while zooming around it
    TimeAxis shownAxis;
    double shownY = 0.0;

    void takePlace();                                           // from the view, if something else has moved it
    void startFromView();
    void showPlace (double ticksPerPixel);
    void showZoomed (double ticksPerPixel);
    void show (const TimeAxis&, double newY);
    double originFor (const Anchor&, double ticksPerPixel) const;
    double limitedOrigin (double, double ticksPerPixel) const;
    double limited (double newY) const                          { return std::clamp (newY, 0.0, std::max (0.0, maxY)); }
};
}
