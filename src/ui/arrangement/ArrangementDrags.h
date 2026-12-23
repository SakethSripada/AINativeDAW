#pragma once

#include "ui/arrangement/ArrangementCanvas.h"

/** What dragging does in the arrangement. Each returns a drag that edits the project live and
    becomes one undo step. */
namespace daw::ui
{
/** Moves the selected clips, or copies them while Shift was held at the start. */
std::unique_ptr<CanvasDrag> makeMoveDrag (ArrangementCanvas&, int clip, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makeTrimDrag (ArrangementCanvas&, int clip, bool isEnd);

/** The fades and the level of an audio clip. */
std::unique_ptr<CanvasDrag> makeFadeDrag (ArrangementCanvas&, int clip, bool isOut);
std::unique_ptr<CanvasDrag> makeGainDrag (ArrangementCanvas&, int clip);

/** Adds a clip and sets its length: of the current pattern if it belongs to the track and
    that is wanted, otherwise of a new one. */
std::unique_ptr<CanvasDrag> makeDrawDrag (ArrangementCanvas&, int track, Ticks at, bool reusePattern);
std::unique_ptr<CanvasDrag> makeSliceDrag (ArrangementCanvas&, int clip);
std::unique_ptr<CanvasDrag> makeMuteDrag (ArrangementCanvas&, int clip);
std::unique_ptr<CanvasDrag> makeEraseDrag (ArrangementCanvas&);
std::unique_ptr<CanvasDrag> makeMarqueeDrag (ArrangementCanvas&, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makePanDrag (ArrangementCanvas&);
}
