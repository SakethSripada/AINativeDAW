#pragma once

#include "ui/support/Hint.h"

namespace daw::ui
{
/** One press, drag and release on a canvas. Destroying it without finish() abandons it, which
    is what Escape does, so each kind of drag takes back its own work.

    The view may scroll below a drag that rests at the edge, so what was grabbed is kept as a time
    and a row, never as a pixel. */
class CanvasDrag
{
public:
    virtual ~CanvasDrag() = default;

    /** Called for the press and then at most once a frame, with the latest place of the pointer
        and after the view has scrolled, so a click is a drag that never moved. */
    virtual void move (const juce::MouseEvent&) = 0;

    /** Every place that the pointer reports on its way, for drags that draw or erase along it. */
    virtual void pass (const juce::MouseEvent&) {}

    /** The pointer is held but hasn't moved for a moment: time for work that would make it stutter. */
    virtual void rest() {}

    virtual void finish() {}

    /** What the hint bar says meanwhile, and the label beside the pointer. */
    virtual juce::String describe() const           { return {}; }

    /** Whether a press alone has done something already that the label can tell. */
    virtual bool actsAtOnce() const                 { return false; }

    virtual juce::MouseCursor cursor() const        { return juce::MouseCursor::NormalCursor; }

    /** Which ways the view goes on scrolling while the pointer is held at its edge. */
    enum class Edges { none, sideways, upright, both };
    virtual Edges edges() const                     { return Edges::both; }
};

/** Whether the pointer has gone far enough to mean a drag and not a click. */
inline bool isRealDrag (const juce::MouseEvent& e)
{
    return e.getDistanceFromDragStart() >= 3;
}
}
