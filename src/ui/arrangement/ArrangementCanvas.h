#pragma once

#include "ui/arrangement/ClipMotion.h"
#include "ui/arrangement/ClipPainter.h"
#include "ui/arrangement/LaneEditor.h"
#include "ui/arrangement/LinkOffer.h"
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
    std::function<void (int clip, Ticks at)> onOpenClip;    // in an editor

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

    /** The line of the slice tool: where it cuts, and the heights in the content that it goes across. */
    struct BladeLine { Ticks at = 0; int top = 0, bottom = 0; bool operator== (const BladeLine&) const = default; };
    void setBlade (std::optional<BladeLine>);
    const std::optional<BladeLine>& bladeLine() const       { return blade; }

    /** The line for a press here: over the clip under the pointer, or with Shift over all tracks. */
    std::optional<BladeLine> bladeAt (juce::Point<float>, juce::ModifierKeys) const;

    /** What a press of the draw tool places: a linked copy of the selected clip if that is on this
        track, or else a new clip. `step` is the distance to the next one while painting. */
    struct Stamp { int track = 0; Ticks start = 0, length = 0, step = 0; int source = 0; bool operator== (const Stamp&) const = default; };
    std::optional<Stamp> stampAt (juce::Point<float>, juce::ModifierKeys, bool isNew = false) const;
    void setStamp (std::optional<Stamp>);
    const std::optional<Stamp>& outline() const           { return stamp; }

    /** The part of a stretch of a track that no clip fills, around the pointer. */
    static std::optional<TimeRange> roomIn (const std::vector<ClipItem>&, int track, Ticks start, Ticks end, Ticks pointer);

    ClipPainter& clipPainter()                              { return painter; }
    /** Shows clips where a drag has them, while the project still has them elsewhere: changing many of them for
        every step would make the drag stutter. `distance` is from where they were when it began, and on this
        track if it isn't 0. Copies leave the clips that they are of in place. */
    void carry (const std::vector<int>& clips, bool areCopies);
    void carryTo (Ticks distance, int track);
    /** The project has them, or their copies, at this distance now. */
    void carriedArrived (const std::vector<int>& clips, Ticks distance);
    void endCarrying();
    bool isCarrying() const                                 { return carried.has_value(); }

    LaneEditor& laneEditor()                                { return lanes; }
    const LaneEditor& laneEditor() const                    { return lanes; }
    LinkOffer& linkOffer()                                  { return offer; }

    /** After scrolling or zooming. */
    void viewMoved();

    /** Marks the clips that look different from when they were last drawn and lets those that have another
        place go there, or marks everything if the rows themselves changed. */
    void clipsChanged();
    void repaintLanes();
    void toolChanged();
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
    void modifierKeysChanged (const juce::ModifierKeys&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const LibraryItems&) override;
    juce::Rectangle<int> newTrackStrip() const override;

private:
    ClipPainter painter;
    ClipMotion motion;
    motion::Steps motionSteps, carrySteps;
    LaneEditor lanes;
    SnapPlaces places;                                      // for the drag that goes on
    std::vector<ArrangementLayout::Row> drawnRows;
    std::vector<std::vector<ArrangementLayout::Block>> drawnBlocks;
    std::vector<int> drawnSelection;
    int drawnTrack = 0;
    juce::Rectangle<int> marquee;
    int hoveredClip = 0, hoveredPattern = 0;
    std::map<int, motion::Glide> lights;            // of the clip under the pointer, and of those it has just left
    void stepLights (double seconds);
    static constexpr int playheadGlow = 3;          // pixels on each side of the line
    int playheadX = -1;
    std::optional<BladeLine> blade;
    std::optional<Stamp> stamp;

    struct Carried
    {
        std::set<int> clips;
        bool areCopies = false;
        motion::Glide distance;
        Ticks arrived = 0;                          // how far the project has them
        int track = 0;
    };
    std::optional<Carried> carried;
    bool isCarriedAway (const ArrangementLayout::Block& b) const    { return carried && ! carried->areCopies && carried->clips.contains (b.clip); }
    template <class Use> void eachCarried (Use&&) const;            // with its area and the axis that shows it there
    void repaintCarried();
    void paintCarried (juce::Graphics&, juce::Rectangle<int> visible);

    LinkOffer offer;
    bool wasRecording = false;

    bool isInLane (juce::Point<int> p) const        { return layout.laneAt (toContent (p).y) != nullptr; }
    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    void stepTake (const ArrangementLayout::Block&, int by);
    void collectPlaces();
    void setHovered (const ArrangementLayout::Hit&);
    void repaintBlock (const ArrangementLayout::Row&, const ArrangementLayout::Block&);
    template <class Wanted> void repaintBlocks (Wanted&&);
    juce::Rectangle<float> areaOf (const ArrangementLayout::Row& r, const ArrangementLayout::Block& b) const    { return areaOf (r, b, state.axis); }
    juce::Rectangle<float> areaOf (const ArrangementLayout::Row&, const ArrangementLayout::Block&, const TimeAxis&) const;
    std::optional<juce::Rectangle<float>> newClipArea() const;      // of the clip that the editors offer, if its row is there
    void showWhatPressDoes (juce::Point<float>, juce::ModifierKeys);
    void aimAgain();
    ClipPainter::Style styleOf (const ArrangementLayout::Block&) const;
    void paintRows (juce::Graphics&, juce::Rectangle<int> visible);
    void paintMoving (juce::Graphics&, juce::Rectangle<int> visible);
    void paintBlade (juce::Graphics&) const;
    void paintStamp (juce::Graphics&, juce::Rectangle<int> visible);
    juce::Rectangle<float> areaOf (const Stamp&) const;
    void placeOffer();
    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintGround (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintRow (juce::Graphics&, const ArrangementLayout::Row&, juce::Rectangle<int> visible);
    void paintNewClip (juce::Graphics&) const;
    void paintMarks (juce::Graphics&) const;
    void paintRecording (juce::Graphics&) const;
    void paintEmptyState (juce::Graphics&) const;
};
}
