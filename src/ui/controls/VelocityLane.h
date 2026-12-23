#pragma once

#include "ui/support/NoteDrag.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** A stem for each note of the current lane, as high as its velocity. Dragging across draws
    a curve; if notes are selected only those change. */
class VelocityLane final : public juce::Component, public HintSource
{
public:
    /** toX gives the pixel of a time in the pattern in this component's coordinates. */
    VelocityLane (Workspace&, std::function<float (Ticks)> toX);

    void setChannel (int track);
    bool cancelDrag();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int topGap = 8, bottomGap = 3, reach = 6;

private:
    Workspace& workspace;
    std::function<float (Ticks)> toX;
    int channel = 0, lastVelocity = 0;
    std::optional<NoteDrag> drag;
    NoteList edited;
    juce::Point<float> last;
    Ticks hovered = -1;

    const NoteList& notes() const;
    int velocityAt (float y) const;
    float yOf (int velocity) const;
    Ticks noteNear (float x) const;             // the start of the closest note, or -1
    void setHovered (Ticks);
    void drawTo (juce::Point<float>);
};
}
