#pragma once

#include "ui/arrangement/LaneEditor.h"

/** What dragging does in an automation lane. */
namespace daw::ui
{
/** Moves a point, between the points beside it. */
std::unique_ptr<CanvasDrag> makePointDrag (LaneEditor&, const AutomationKey&, int index, const juce::MouseEvent&);

/** Moves all selected points, and what they pass over goes. */
std::unique_ptr<CanvasDrag> makePointsDrag (LaneEditor&, const AutomationKey&, const AutomationPoint& grabbed, const juce::MouseEvent&);

/** Selects the points in a rectangle. */
std::unique_ptr<CanvasDrag> makePointMarquee (LaneEditor&, const AutomationKey&, const juce::MouseEvent&);

/** Bends the line after a point. A flat line has nothing to bend, so it moves up and down. */
std::unique_ptr<CanvasDrag> makeLineDrag (LaneEditor&, const AutomationKey&, int index);

/** Draws freely and replaces what it passes over. */
std::unique_ptr<CanvasDrag> makeFreehandDrag (LaneEditor&, const AutomationKey&, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makePointEraseDrag (LaneEditor&, const AutomationKey&);
}
