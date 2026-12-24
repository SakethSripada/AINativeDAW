#pragma once

#include "ui/arrangement/ClipPainter.h"
#include "ui/arrangement/LaneEditor.h"
#include "ui/browser/BrowserItem.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Pane.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The timeline: grid, clips and playhead, drawn by one component. */
class ArrangementCanvas final : public juce::Component, public HintSource, public DropReceiver, public FrameClock::Client
{
public:
    ArrangementCanvas (Workspace&, ArrangementState&, ArrangementLayout&, const LaneValues&);
    ~ArrangementCanvas() override;

    std::function<void()> onViewMoved;                      // the scroll position or zoom changed here
    std::function<void (int clip, Ticks at)> onClipMenu;
    std::function<void (int clip)> onTakeMenu;

    Workspace& workspace;
    ArrangementState& state;
    ArrangementLayout& layout;

    juce::Point<int> toContent (juce::Point<int> p) const   { return p.translated (0, state.scrollY); }
    Ticks snapped (Ticks, juce::ModifierKeys) const;        // to the nearest grid line, unless Alt is held
    Ticks grid (juce::ModifierKeys) const;

    void setMarquee (juce::Rectangle<int> contentArea);     // empty to remove it
    bool cancelDrag();

    /** A line where a dragged section would go. */
    void setDropLine (std::optional<Ticks> t)       { dropLine = t; repaint(); }

    void paint (juce::Graphics&) override;
    void frame (double) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const BrowserItems&) override;

private:
    ClipPainter painter;
    LaneEditor lanes;
    std::unique_ptr<CanvasDrag> drag;
    juce::Rectangle<int> marquee;
    int hoveredClip = 0, hoveredPattern = 0;
    int playheadX = -1;
    std::optional<Ticks> dropLine;
    bool isFollowing = true, wasPlaying = false, wasRecording = false;

    bool isInLane (juce::Point<int> p) const        { return layout.laneAt (toContent (p).y) != nullptr; }
    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    void stepTake (const ArrangementLayout::Block&, int by);
    void setHovered (const ArrangementLayout::Hit&);
    juce::Rectangle<float> areaOf (const ArrangementLayout::Row&, const ArrangementLayout::Block&) const;
    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintRow (juce::Graphics&, const ArrangementLayout::Row&, juce::Rectangle<int> visible);
    void paintMarks (juce::Graphics&) const;
    void paintRecording (juce::Graphics&) const;
    void paintEmptyState (juce::Graphics&) const;
};

/** Wheel and pinch gestures, which the ruler and the track list share with the canvas. */
bool scrollOrZoom (ArrangementState&, const juce::MouseEvent& relativeToCanvas, const juce::MouseWheelDetails&);
}
