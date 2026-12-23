#pragma once

#include "ui/arrangement/LaneEditor.h"

/** What dragging does in an automation lane. */
namespace daw::ui
{
/** Moves a point, between the points beside it. */
std::unique_ptr<CanvasDrag> makePointDrag (const LaneEditor&, const AutomationKey&, int index, const juce::MouseEvent&);

/** Bends the line after a point. A flat line has nothing to bend, so it moves up and down. */
std::unique_ptr<CanvasDrag> makeLineDrag (const LaneEditor&, const AutomationKey&, int index);

/** Draws freely and replaces what it passes over. */
std::unique_ptr<CanvasDrag> makeFreehandDrag (const LaneEditor&, const AutomationKey&, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makePointEraseDrag (const LaneEditor&, const AutomationKey&);
}
