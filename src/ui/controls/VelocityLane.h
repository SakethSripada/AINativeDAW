#pragma once

#include "ui/support/NoteDrag.h"
#include "ui/support/ShownNotes.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** A stem for each note of the current lane, as high as its velocity. Dragging across draws
    a curve; if several notes are selected only those change. */
class VelocityLane final : public juce::Component, public HintSource
{
public:
    /** toX gives the pixel of a time in the pattern in this component's coordinates. */
    VelocityLane (Workspace&, const ShownNotes&, Timeline&, std::function<float (Ticks)> toX);

    /** At this height it only shows the stems, and a press opens it. */
    static constexpr int foldedHeight = 20;
    std::function<void()> onOpen;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int topGap = 8, bottomGap = 3, reach = 6;

private:
    class Drawing;

    Workspace& workspace;
    const ShownNotes& shown;
    Timeline& timeline;
    std::function<float (Ticks)> toX;
    Ticks hovered = -1;

    bool isFolded() const                       { return getHeight() <= foldedHeight; }
    float openness() const                      { return juce::jlimit (0.0f, 1.0f, (float) (getHeight() - foldedHeight) / 24.0f); }
    int velocityAt (float y) const;
    float yOf (int velocity) const;
    Ticks noteNear (float x) const;             // the start of the closest note, or -1
    void setHovered (Ticks);
};
}
