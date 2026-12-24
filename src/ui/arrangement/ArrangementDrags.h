#pragma once

#include "ui/arrangement/ArrangementCanvas.h"

/** What dragging does in the arrangement. Each returns a drag that edits the project live and
    becomes one undo step. */
namespace daw::ui
{
/** Moves the selected clips, or copies them while Shift was held at the start. */
std::unique_ptr<CanvasDrag> makeMoveDrag (ArrangementCanvas&, int clip, const juce::MouseEvent&, std::vector<int> selectedBefore);
std::unique_ptr<CanvasDrag> makeTrimDrag (ArrangementCanvas&, int clip, bool isEnd);

/** The fades and the level of an audio clip. */
std::unique_ptr<CanvasDrag> makeFadeDrag (ArrangementCanvas&, int clip, bool isOut);
std::unique_ptr<CanvasDrag> makeGainDrag (ArrangementCanvas&, int clip);

/** Places what the outline of the draw tool shows, again and again as far as it is dragged. */
std::unique_ptr<CanvasDrag> makePaintDrag (ArrangementCanvas&, const ArrangementCanvas::Stamp&);

/** Cuts the clip under the pointer, and the others that it is dragged across. */
std::unique_ptr<CanvasDrag> makeSliceDrag (ArrangementCanvas&, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makeEraseDrag (ArrangementCanvas&);
std::unique_ptr<CanvasDrag> makeMarqueeDrag (ArrangementCanvas&, const juce::MouseEvent&);
}
