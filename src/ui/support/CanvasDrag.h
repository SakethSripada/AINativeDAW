#pragma once

#include "ui/support/Hint.h"

namespace daw::ui
{
/** One press, drag and release on a canvas. Destroying it without finish() abandons it, which
    is what Escape does, so each kind of drag takes back its own work. */
class CanvasDrag
{
public:
    virtual ~CanvasDrag() = default;

    /** Called for the press and for every movement, so a click is a drag that never moved. */
    virtual void move (const juce::MouseEvent&) = 0;
    virtual void finish() {}

    /** What the hint bar says meanwhile. */
    virtual juce::String describe() const           { return {}; }

    virtual juce::MouseCursor cursor() const        { return juce::MouseCursor::NormalCursor; }
};

/** Whether the pointer has gone far enough to mean a drag and not a click. */
inline bool isRealDrag (const juce::MouseEvent& e)
{
    return e.getDistanceFromDragStart() >= 3;
}
}
