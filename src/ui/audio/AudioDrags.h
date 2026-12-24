#pragma once

#include "ui/audio/AudioCanvas.h"

namespace daw::ui
{
/** Takes a place in the file to another beat, and what lies around it along. With Shift the pin stays on its beat
    and goes to another attack. A place that has no pin yet gets one as soon as it moves. */
std::unique_ptr<CanvasDrag> makePinDrag (AudioCanvas&, double seconds, const juce::MouseEvent&);

/** Where the clip begins or ends, or the part of it that loops. */
std::unique_ptr<CanvasDrag> makeEdgeDrag (AudioCanvas&, bool isEnd, const juce::MouseEvent&);

std::unique_ptr<CanvasDrag> makeClipFadeDrag (AudioCanvas&, bool isOut, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makeFadeCurveDrag (AudioCanvas&, bool isOut);
std::unique_ptr<CanvasDrag> makeClipGainDrag (AudioCanvas&);
std::unique_ptr<CanvasDrag> makeCutDrag (AudioCanvas&);

/** Scrolls. A click plays from there. */
std::unique_ptr<CanvasDrag> makeLookDrag (AudioCanvas&, const juce::MouseEvent&);

/** Where a cut or a pin goes for the pointer: an attack that is close, or the grid. On the axis. */
Ticks cutPlace (const AudioState&, double x, juce::ModifierKeys);

/** The time of the song at a place on the axis, for a clip that can be heard there; 0 at the earliest. */
Ticks songTime (const AudioState&, double place);
}
