#include "Timeline.h"
#include "ui/support/WheelTurn.h"

namespace daw::ui
{
namespace
{
class PanDrag final : public CanvasDrag
{
public:
    PanDrag (Timeline& t, juce::Point<float> p) : timeline (t), last (p) {}

    void move (const juce::MouseEvent& e) override
    {
        const auto by = last - e.position;
        last = e.position;
        timeline.scrollBy (by);
    }

    juce::MouseCursor cursor() const override       { return juce::MouseCursor::DraggingHandCursor; }
    Edges edges() const override                    { return Edges::none; }

private:
    Timeline& timeline;
    juce::Point<float> last;
};
}

Timeline::Timeline (juce::Component& c, TimeAxis& a, double& y, double finest, double coarsest, const TimeShape& shape)
    : view (a, y, finest, coarsest, shape), canvas (c), axis (a), scrollY (y)
{
    canvas.addChildComponent (readout);
}

double Timeline::xIn (const juce::MouseEvent& e) const          { return std::max (0.0, (double) e.getEventRelativeTo (&canvas).position.x - left); }
void Timeline::moved()                                          { if (onMoved) onMoved(); }

std::optional<juce::Point<int>> Timeline::movePicture()
{
    // What a drag draws stays at the pointer while the content moves away under it.
    if (held == nullptr) return picture->follow();
    canvas.repaint();
    return {};
}

//==============================================================================
bool Timeline::wheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const WheelTurn turn (w);
    if (e.mods.isCommandDown() && e.mods.isShiftDown()) return false;
    if (turn.up == 0.0) return true;
    isFollowing = false;

    const double acrossUnit = turn.isSmooth ? WheelTurn::points : lineWidth, downUnit = turn.isSmooth ? WheelTurn::points : lineHeight;

    if (e.mods.isCommandDown())     view.zoomAround (xIn (e), std::pow (2.0, turn.up * (turn.isSmooth ? 4.0 : 1.6)), turn.isSmooth);
    else if (e.mods.isShiftDown())  view.scrollBy (-turn.along() * acrossUnit, 0.0, turn.isSmooth);
    else                            view.scrollBy (-turn.right * acrossUnit, -turn.down * downUnit, turn.isSmooth);
    if (turn.isSmooth || motion::isReduced) moved();
    return true;
}

void Timeline::magnify (const juce::MouseEvent& e, float factor)
{
    if (factor <= 0.0f) return;
    isFollowing = false;
    view.zoomAround (xIn (e), factor, true);
    moved();
}

void Timeline::zoomAround (double x, double factor)
{
    isFollowing = false;
    view.zoomAround (x, factor, false);
    if (motion::isReduced) moved();
}

void Timeline::travel (TimeAxis to, double y)
{
    view.travel (to.origin, to.ticksPerPixel, y);
    if (motion::isReduced) moved();
}

void Timeline::scrollBy (juce::Point<float> pixels)
{
    if (pixels.isOrigin()) return;
    isFollowing = false;
    view.scrollBy (pixels.x, pixels.y, true);
    moved();
}

void Timeline::scrollTo (double origin, double y)
{
    isFollowing = false;
    view.set (origin, axis.ticksPerPixel, y);
}

//==============================================================================
std::unique_ptr<CanvasDrag> Timeline::makePanDrag (const juce::MouseEvent& e)      { return std::make_unique<PanDrag> (*this, e.position); }

void Timeline::press (std::unique_ptr<CanvasDrag> d, const juce::MouseEvent& e)
{
    if (d == nullptr) return;
    view.stop();                // what was pressed has to stay under the pointer
    held = std::move (d);
    pointer.emplace (e);
    hasPointerMoved = false;
    restingFor = 0.0;
    edge = {};
    apply();
}

void Timeline::drag (const juce::MouseEvent& e)
{
    if (held == nullptr) return;
    held->pass (e);
    pointer.emplace (e);
    hasPointerMoved = true;
}

void Timeline::release (const juce::MouseEvent& e)
{
    if (held == nullptr) return;
    if (pointer && pointer->position != e.position) drag (e);
    if (std::exchange (hasPointerMoved, false)) held->move (e);
    readout.hide();
    pointer.reset();
    if (auto finished = std::move (held)) finished->finish();
}

void Timeline::say (const juce::String& text, juce::Point<int> at)
{
    if (held == nullptr) readout.show (text, at);
}

bool Timeline::cancel()
{
    if (held == nullptr) return false;
    held.reset();
    pointer.reset();
    readout.hide();
    return true;
}

void Timeline::apply()
{
    held->move (*pointer);
    if (held != nullptr && pointer) readout.show (held->actsAtOnce() || isRealDrag (*pointer) ? held->describe() : juce::String(), pointer->getEventRelativeTo (&canvas).getPosition());
}

//==============================================================================
/** Nothing until 20 pixels before the edge, then growing with the square of the depth: slow
    enough to stop at a bar, fast enough for a whole song. */
double Timeline::edgeSpeed (double place, double length)
{
    constexpr double zone = 20.0, slowest = 40.0, range = 1400.0, deepest = 80.0;
    const double depth = place < zone ? place - zone : place > length - zone ? place - (length - zone) : 0.0;
    if (depth == 0.0 || length < 4.0 * zone) return 0.0;
    const double part = std::min (1.0, std::abs (depth) / deepest);
    return (slowest + range * part * part) * (depth < 0.0 ? -1.0 : 1.0);
}

bool Timeline::EdgeScroll::step (const CanvasDrag& d, const juce::MouseEvent& e, juce::Rectangle<float> area, double seconds)
{
    using Edges = CanvasDrag::Edges;
    const auto edges = d.edges();
    double wantedX = 0.0, wantedY = 0.0;

    if (edges != Edges::none && isRealDrag (e))
    {
        wantedX = edges != Edges::upright ? edgeSpeed (e.position.x - area.getX(), area.getWidth()) : 0.0;
        wantedY = edges != Edges::sideways ? edgeSpeed (e.position.y - area.getY(), area.getHeight()) : 0.0;

        // A drag that begins near an edge doesn't scroll before it has left it.
        if (wantedX == 0.0 && wantedY == 0.0) hasBeenInside = true;
        if (! hasBeenInside && area.contains (e.position)) wantedX = wantedY = 0.0;
    }

    const double ease = 1.0 - std::exp (-seconds / 0.06);
    const auto approach = [ease] (double& speed, double goal)
    {
        speed += (goal - speed) * ease;
        if (goal == 0.0 && std::abs (speed) < 4.0) speed = 0.0;
    };
    approach (x, wantedX);
    approach (y, wantedY);
    return isMoving();
}

//==============================================================================
void Timeline::follow (std::optional<double> x, bool isPlaying)
{
    const bool hasStarted = isPlaying && ! wasPlaying, hasStopped = wasPlaying && ! isPlaying;
    wasPlaying = isPlaying;
    if (hasStarted) isFollowing = true;
    if (! x || ! isFollowing || held != nullptr || view.isMoving() || ! (isPlaying || hasStopped)) return;

    // The page turns as the playhead leaves, and goes back with it when playing stops.
    const double width = canvas.getWidth() - left;
    if (width <= 0.0 || (*x >= 0.0 && *x <= width - 4.0)) return;
    travel ({ axis.ticksPerPixel, std::max (0.0, axis.origin + (*x - 0.1 * width) * axis.ticksPerPixel) }, scrollY);
}

void Timeline::frame (double seconds)
{
    const bool isHeld = held != nullptr && pointer.has_value();
    if (! isHeld && ! view.isMoving()) return steps.rest();
    const double step = steps.next (seconds);
    bool hasMoved = false;

    if (isHeld && edge.step (*held, *pointer, pointer->eventComponent->getLocalBounds().withTrimmedLeft (pointer->eventComponent == &canvas ? left : 0).toFloat(), step))
    {
        const auto before = std::pair (axis.origin, scrollY);
        view.scrollBy (edge.x * step, edge.y * step, true);
        hasMoved = before != std::pair (axis.origin, scrollY);
        if (hasMoved) isFollowing = false;
    }

    if (view.step (step)) hasMoved = true;
    if (hasMoved) moved();
    if (! isHeld) return;

    if (std::exchange (hasPointerMoved, false) || hasMoved)
    {
        restingFor = 0.0;
        apply();
    }
    else if (const double before = std::exchange (restingFor, restingFor + step); before < restTime && restingFor >= restTime) held->rest();
}
}
