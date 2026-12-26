#pragma once

#include "ui/arrangement/LaneValues.h"
#include "ui/library/LibraryItem.h"
#include "ui/controls/ValueControl.h"
#include "ui/support/ChannelValues.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
/** The track headers beside the timeline, drawn by one component. */
class TrackList final : public juce::Component, public HintSource, public DropReceiver, public FrameClock::Client,
                        private Workspace::Listener
{
public:
    TrackList (Workspace&, ArrangementState&, ArrangementLayout&, const LaneValues&, Timeline&);
    ~TrackList() override;

    std::function<void()> onLayoutChanged;          // a group folded or a height changed
    std::function<void()> onRowsMoved;              // they are shown elsewhere, but belong where they did
    std::function<void (int channel)> onToggleAutomation;

    void viewMoved()                                { picture.follow(); }
    void rename (int track);
    bool isDragging() const                         { return pressed.track != 0; }

    void paint (juce::Graphics&) override;
    void frame (double) override;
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
    enum class Part { none, name, tile, arm, mute, solo, level, pan, fold, edge, automation, silence };

    /** Where the parts of one header are, in this component's coordinates. */
    struct Places
    {
        juce::Rectangle<int> row, tile, name, arm, mute, solo, level, pan, fold, count, automation, silence, meter;
        Places (const ArrangementLayout::Row&, const TrackItem&, commands::Silence, int scrollY, int width);
        static juce::Rectangle<int> meterOf (juce::Rectangle<int> row);
        Part at (juce::Point<int>) const;
    };

    struct Hovered { int track = 0; Part part = Part::none; bool operator== (const Hovered&) const = default; };

    Workspace& workspace;
    ArrangementState& state;
    ArrangementLayout& layout;
    const LaneValues& values;
    Timeline& timeline;
    KeptPicture& picture;                           // belongs to this component
    Hovered hovered, pressed;
    FineDrag valueDrag;
    std::optional<ProjectDrag> change;
    ChannelValues held;                         // what the knobs of its track show meanwhile
    int heightBefore = 0;
    bool isSelectingOnRelease = false;              // one of several that are selected was pressed, perhaps to drag them all
    juce::String toggleTo;                          // while dragging across mute or solo buttons
    std::set<int> toggled;
    std::vector<commands::Session::PropertyValue> toggles;

    /** Rows that are dragged to another place. The others are as they were when it began. */
    struct Moving
    {
        struct Other { int track = 0, parent = 0, depth = 0, height = 0; bool isOpenGroup = false; };
        struct Place { int above = 0, depth = 0; bool operator== (const Place&) const = default; };

        std::vector<int> tracks, rows;              // what is moved, and every row that goes along
        std::vector<Other> others;
        int grabbedAt = 0, depth = 0;               // from the top of the first row; how deep in groups it was
        Place home, place;
    };
    std::optional<Moving> moving;
    std::unique_ptr<juce::TextEditor> editor;
    std::map<int, ChannelValues> drawnValuesOf;     // of tracks with automation
    ChannelValues valuesOf (const TrackItem&) const;
    std::map<int, std::pair<int, int>> drawnMeters; // pixels last drawn, left and right

    std::map<int, juce::String> drawnValues;        // of the lanes, by height in the content
    AutomationKey hoveredLane;

    Places placesOf (const ArrangementLayout::Row& r, const TrackItem& t) const     { return { r, t, workspace.scene.silenceOf (t.number), state.top(), getWidth() }; }
    void cure (int track);
    juce::String cureOf (int track) const;
    Hovered find (juce::Point<int>) const;
    juce::Rectangle<int> areaOf (const ArrangementLayout::Lane&) const;
    void paintLane (juce::Graphics&, const ArrangementLayout::Lane&);
    juce::String textNow (const AutomationKey&) const;          // what a lane is at the playhead
    void paintMaster (juce::Graphics&, const ArrangementLayout::Row&);
    void setHoveredLane (const ArrangementLayout::Lane*);
    void showLaneMenu (const ArrangementLayout::Lane&);
    void showLaneValues (const ArrangementLayout::Lane&);
    void paintPlate (juce::Graphics&, juce::Rectangle<int> row) const;
    static void paintMark (juce::Graphics&, juce::Rectangle<int> row, int depth, juce::Colour);
    int placeOf (const TrackItem&) const;
    void paintSwitches (juce::Graphics&, const TrackItem&, const Places&) const;
    void paintValues (juce::Graphics&, const TrackItem&, const Places&) const;
    bool isUnderPointer (int track, Part part) const           { return hovered == Hovered { track, part } || pressed == Hovered { track, part }; }
    void paintRow (juce::Graphics&, const ArrangementLayout::Row&);
    void paintTrack (juce::Graphics&, const TrackItem&, const Places&);
    void toggle (int track, Part);
    void click (const juce::MouseEvent&);
    std::unique_ptr<CanvasDrag> dragFor (Part);
    void dragValue (const juce::MouseEvent&);
    void dragEdge (const juce::MouseEvent&);
    void beginMoving (const juce::MouseEvent&);
    void dragRows (const juce::MouseEvent&);
    Moving::Place placeFor (int top, int depth) const;
    void finishDrag (bool shouldKeep);
    void finishRename (int track, bool shouldKeep);
    void recordingChanged() override                { repaint(); }
};

/** A picture for a track, guessed from its name because tracks don't record what they are. */
/** By what it plays, or by its name while it plays nothing. */
bool isDrums (const TrackItem&);
}
