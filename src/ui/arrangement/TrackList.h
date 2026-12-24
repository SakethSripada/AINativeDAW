#pragma once

#include "ui/arrangement/LaneValues.h"
#include "ui/library/LibraryItem.h"
#include "ui/controls/ValueControl.h"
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
    std::function<void (int channel)> onToggleAutomation;

    void viewMoved()                                { picture.follow(); }
    void rename (int track);
    bool cancelDrag();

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
    enum class Part { none, name, arm, mute, solo, fader, fold, edge, automation, silence };

    /** Where the parts of one header are, in this component's coordinates. */
    struct Places
    {
        juce::Rectangle<int> row, icon, name, arm, mute, solo, fader, level, fold, automation, silence, meter;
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
    ValueSpec levelSpec = ValueSpec::level ("Level");
    FineDrag faderDrag;
    std::optional<ProjectDrag> change;
    int heightBefore = 0, insertionY = -1;
    juce::String toggleTo;                          // while dragging across mute or solo buttons
    std::set<int> toggled;
    std::vector<commands::Session::PropertyValue> toggles;
    std::unique_ptr<juce::TextEditor> editor;
    std::map<int, std::pair<int, int>> drawnMeters; // pixels last drawn, left and right

    std::map<int, juce::String> drawnValues;        // of the lanes, by height in the content
    AutomationKey hoveredLane;

    Places placesOf (const ArrangementLayout::Row& r, const TrackItem& t) const     { return { r, t, workspace.scene.silenceOf (t.number), state.top(), getWidth() }; }
    void cure (int track);
    void unsoloAll();
    juce::String cureOf (int track) const;
    Hovered find (juce::Point<int>) const;
    juce::Rectangle<int> areaOf (const ArrangementLayout::Lane&) const;
    void paintLane (juce::Graphics&, const ArrangementLayout::Lane&);
    void paintMaster (juce::Graphics&, const ArrangementLayout::Row&);
    void setHoveredLane (const ArrangementLayout::Lane*);
    void showLaneMenu (const ArrangementLayout::Lane&);
    void paintPlate (juce::Graphics&, juce::Rectangle<int> row) const;
    static void paintMark (juce::Graphics&, juce::Rectangle<int> row, int depth, juce::Colour);
    void paintTrack (juce::Graphics&, const TrackItem&, const Places&);
    void toggle (int track, Part);
    void dropTrack();
    void finishRename (int track, bool shouldKeep);
    void recordingChanged() override                { repaint(); }
};

/** A picture for a track, guessed from its name because tracks don't record what they are. */
Icon iconFor (const TrackItem&);
}
