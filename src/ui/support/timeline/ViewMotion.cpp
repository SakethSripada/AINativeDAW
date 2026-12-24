#include "ViewMotion.h"

namespace daw::ui
{
ViewMotion::ViewMotion (TimeAxis& a, double& top, double f, double c, const TimeShape& s)
    : finest (f), coarsest (c), axis (a), y (top), shape (s)
{
    startFromView();
}

/** On a whole pixel, so that a view can move what it painted instead of painting it again. */
void ViewMotion::showPlace (double ticksPerPixel)
{
    show ({ ticksPerPixel, std::round (origin.value() / ticksPerPixel) * ticksPerPixel }, height.value());
}

void ViewMotion::showZoomed (double ticksPerPixel)      { show ({ ticksPerPixel, origin.value() }, height.value()); }

void ViewMotion::show (const TimeAxis& a, double newY)
{
    axis = shownAxis = a;
    y = shownY = newY;
}

void ViewMotion::takePlace()
{
    if (axis != shownAxis || y != shownY) startFromView();
}

void ViewMotion::startFromView()
{
    anchor.reset();
    wantedScale = axis.ticksPerPixel;
    origin.jump (axis.origin);
    scale.jump (std::log (wantedScale));
    height.jump (y);
    show (axis, y);
}

void ViewMotion::set (double newOrigin, double ticksPerPixel, double newY)
{
    anchor.reset();
    wantedScale = std::clamp (ticksPerPixel, finest, coarsest);
    origin.jump (limitedOrigin (newOrigin, wantedScale));
    scale.jump (std::log (wantedScale));
    height.jump (limited (newY));
    showPlace (wantedScale);
}

void ViewMotion::stop()
{
    takePlace();
    if (isMoving()) set (axis.origin, axis.ticksPerPixel, y);
}

double ViewMotion::originFor (const Anchor& a, double ticksPerPixel) const
{
    return limitedOrigin ((shape.pixelOf (a.tick, ticksPerPixel) - a.pixel) * ticksPerPixel, ticksPerPixel);
}

double ViewMotion::limitedOrigin (double wanted, double ticksPerPixel) const
{
    if (end) wanted = std::min (wanted, (shape.pixelOf (end->tick, ticksPerPixel) + end->margin - end->width) * ticksPerPixel);
    return std::max (0.0, wanted);
}

void ViewMotion::scrollBy (double dx, double dy, bool isSmooth)
{
    takePlace();
    if (isSmooth) return set (origin.value() + dx * axis.ticksPerPixel, axis.ticksPerPixel, height.value() + dy);

    if (dx != 0.0)
    {
        // The zoom that is still going on ends here, because its anchor would move away.
        if (std::exchange (anchor, std::nullopt)) { wantedScale = axis.ticksPerPixel; scale.jump (std::log (wantedScale)); }
        origin.to (limitedOrigin (origin.target() + dx * axis.ticksPerPixel, axis.ticksPerPixel), motion::time::wheel);
    }

    if (dy != 0.0) height.to (limited (height.target() + dy), motion::time::wheel);
    if (motion::isReduced) showPlace (axis.ticksPerPixel);
}

void ViewMotion::zoomAround (double x, double factor, bool isSmooth)
{
    takePlace();
    const bool isSamePlace = anchor && std::abs (anchor->pixel - x) < 2.0;
    const Anchor held = isSamePlace ? *anchor : Anchor { x, shape.tickAt (axis.origin / axis.ticksPerPixel + x, axis.ticksPerPixel) };
    const double next = std::clamp (wantedScale / factor, finest, coarsest);

    if (isSmooth || motion::isReduced)
    {
        set (originFor (held, next), next, y);
        anchor = held;
        return showZoomed (next);
    }

    anchor = held;
    wantedScale = next;
    scale.to (std::log (next), motion::time::wheel);
    origin.jump (axis.origin);
}

void ViewMotion::travel (double newOrigin, double ticksPerPixel, double newY)
{
    takePlace();
    anchor.reset();
    wantedScale = std::clamp (ticksPerPixel, finest, coarsest);
    origin.to (limitedOrigin (newOrigin, wantedScale), motion::time::travel);
    scale.to (std::log (wantedScale), motion::time::travel);
    height.to (limited (newY), motion::time::travel);
    if (motion::isReduced) showPlace (wantedScale);
}

bool ViewMotion::step (double seconds)
{
    takePlace();
    if (! isMoving()) return false;

    const double ticksPerPixel = scale.step (seconds, 0.0003) ? std::exp (scale.value()) : wantedScale;
    if (anchor) origin.jump (originFor (*anchor, ticksPerPixel));
    else        origin.step (seconds, ticksPerPixel * 0.25);
    height.step (seconds, 0.25);
    if (anchor) showZoomed (ticksPerPixel); else showPlace (ticksPerPixel);
    return true;
}
}
