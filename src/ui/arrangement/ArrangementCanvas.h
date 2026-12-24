#pragma once

#include "ui/arrangement/ClipPainter.h"
#include "ui/arrangement/LaneEditor.h"
#include "ui/library/LibraryItem.h"
#include "ui/support/Pane.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/SnapPlaces.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The timeline: grid, clips and playhead, drawn by one component. */
class ArrangementCanvas final : public juce::Component, public HintSource, public DropReceiver
{
public:
    ArrangementCanvas (Workspace&, ArrangementState&, ArrangementLayout&, const LaneValues&);

    std::function<void (int clip, Ticks at)> onClipMenu;
    std::function<void (int clip)> onTakeMenu;

    Workspace& workspace;
    ArrangementState& state;
    ArrangementLayout& layout;
    Timeline timeline;

    juce::Point<int> toContent (juce::Point<int> p) const   { return p.translated (0, state.top()); }

    /** To the nearest grid line, or to a clip, a section, the loop or the playhead if one of them is
        closer. Nowhere while Alt is held or the grid is off. */
    Ticks snapped (Ticks, juce::ModifierKeys) const;
    Ticks grid (juce::ModifierKeys) const;

    void setMarquee (juce::Rectangle<int> contentArea);     // empty to remove it
    bool cancelDrag();

    /** A line where a dragged section would go. */
    void setDropLine (std::optional<Ticks>);

    /** Marks the clips that look different from when they were last drawn, or everything if the
        rows themselves changed. */
    /** After scrolling or zooming. */
    void viewMoved();

    void clipsChanged();
    void repaintLanes();
    void selectionChanged();

    /** Moves the view, the drag and the playhead on, and returns where the playhead is. */
    int frame (double seconds);

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent& e, float factor) override        { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const LibraryItems&) override;
    juce::Rectangle<int> newTrackStrip() const override;

private:
    ClipPainter painter;
    LaneEditor lanes;
    SnapPlaces places;                                      // for the drag that goes on
    std::vector<ArrangementLayout::Row> drawnRows;
    std::vector<std::vector<ArrangementLayout::Block>> drawnBlocks;
    std::vector<int> drawnSelection;
    int drawnTrack = 0;
    juce::Rectangle<int> marquee;
    int hoveredClip = 0, hoveredPattern = 0;
    static constexpr int playheadGlow = 3;          // pixels on each side of the line
    int playheadX = -1;
    std::optional<Ticks> dropLine;
    bool wasRecording = false;

    bool isInLane (juce::Point<int> p) const        { return layout.laneAt (toContent (p).y) != nullptr; }
    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    void stepTake (const ArrangementLayout::Block&, int by);
    void collectPlaces();
    void setHovered (const ArrangementLayout::Hit&);
    void repaintBlock (const ArrangementLayout::Row&, const ArrangementLayout::Block&);
    template <class Wanted> void repaintBlocks (Wanted&&);
    juce::Rectangle<float> areaOf (const ArrangementLayout::Row&, const ArrangementLayout::Block&) const;
    std::optional<juce::Rectangle<float>> newClipArea() const;      // of the clip that the editors offer, if its row is there
    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintRow (juce::Graphics&, const ArrangementLayout::Row&, juce::Rectangle<int> visible);
    void paintNewClip (juce::Graphics&) const;
    void paintMarks (juce::Graphics&) const;
    void paintRecording (juce::Graphics&) const;
    void paintEmptyState (juce::Graphics&) const;
};
}
