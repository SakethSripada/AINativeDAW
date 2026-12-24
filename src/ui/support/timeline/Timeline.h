#pragma once

#include "ui/support/CanvasDrag.h"
#include "ui/support/KeptPicture.h"
#include "ui/support/timeline/PointerReadout.h"
#include "ui/support/timeline/ViewMotion.h"

namespace daw::ui
{
/** What every view with time across it does the same way: scrolling, zooming, following the
    playhead, and drags that go on scrolling at the edge. Rulers, lanes and headers beside a
    canvas hand their wheel and their drags to the timeline of the canvas.

    Everything happens in frame(), however many events a mouse sends. */
class Timeline
{
public:
    Timeline (juce::Component& canvas, TimeAxis&, double& scrollY, double finest, double coarsest, const TimeShape& = ViewMotion::evenly());

    ViewMotion view;
    int left = 0;               // where time begins on the canvas, if there are names before it

    /** The place has changed: limits are to be kept and views to be drawn. */
    std::function<void()> onMoved;

    /** False for what isn't about time, which is the height of rows with Ctrl and Shift. */
    bool wheel (const juce::MouseEvent&, const juce::MouseWheelDetails&);
    void magnify (const juce::MouseEvent&, float factor);
    void zoomAround (double x, double factor);
    void travel (TimeAxis, double y);
    void scrollBy (juce::Point<float> pixels);          // at once, with the pointer that holds the view
    void scrollTo (double origin, double y);            // for scroll bars

    /** Holds the view itself, for the middle button. */
    std::unique_ptr<CanvasDrag> makePanDrag (const juce::MouseEvent&);

    void press (std::unique_ptr<CanvasDrag>, const juce::MouseEvent&);
    void drag (const juce::MouseEvent&);
    void release (const juce::MouseEvent&);
    bool cancel();
    const CanvasDrag* current() const                   { return held.get(); }

    /** Says something beside the pointer while nothing is dragged, such as what a press would do. Empty to stop. */
    void say (const juce::String&, juce::Point<int> at);

    /** Turns the page when the playhead leaves the view, until the user looks elsewhere. A click
        is no look elsewhere, and putting the playhead somewhere is a look at it. */
    void follow (std::optional<double> playheadX, bool isPlaying);
    void followAgain()                                  { isFollowing = true; }
    void frame (double seconds);

    /** Lets the canvas keep what it painted while it scrolls. */
    void keepPicture()                                  { picture = &KeptPicture::addTo (canvas, [this] { return KeptPicture::Place { axis, (int) std::lround (scrollY) }; }); }

    /** To be called by such a canvas when its place has changed. Returns by how many pixels its
        picture was moved, or nothing if all of it will be painted. */
    std::optional<juce::Point<int>> movePicture();

    /** How fast a view scrolls while something is held at this place along a side of this length, in pixels per second. */
    static double edgeSpeed (double place, double length);

    static constexpr double lineHeight = 200.0, lineWidth = 240.0;      // pixels for a wheel's 1.0

private:
    /** How fast the view scrolls while a drag is held at the edge. */
    struct EdgeScroll
    {
        double x = 0.0, y = 0.0;                        // pixels per second
        bool hasBeenInside = false;

        bool step (const CanvasDrag&, const juce::MouseEvent&, juce::Rectangle<float> area, double seconds);
        bool isMoving() const                           { return x != 0.0 || y != 0.0; }
    };

    juce::Component& canvas;
    TimeAxis& axis;
    double& scrollY;
    motion::Steps steps;
    std::unique_ptr<CanvasDrag> held;
    std::optional<juce::MouseEvent> pointer;            // of the drag, at its latest place
    bool hasPointerMoved = false;
    double restingFor = 0.0;                            // seconds since it moved
    static constexpr double restTime = 0.1;
    EdgeScroll edge;
    PointerReadout readout;
    KeptPicture* picture = nullptr;                     // belongs to the canvas
    bool isFollowing = true, wasPlaying = false;

    double xIn (const juce::MouseEvent&) const;
    void moved();
    void apply();
};
}
