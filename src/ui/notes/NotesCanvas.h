#pragma once

#include "ui/notes/HeldNote.h"
#include "ui/notes/NotesState.h"
#include "ui/support/timeline/Timeline.h"
#include "ui/support/WheelTurn.h"

namespace daw::ui
{
/** Leaves the grid, or changes the velocity when a note is dragged up or down. */
inline bool ignoresGrid (juce::ModifierKeys m)
{
   #if JUCE_MAC
    return m.isCommandDown();
   #else
    return m.isAltDown();
   #endif
}

/** Copies at any moment of a drag. Shift does so too, but only if it was held at the press. */
inline bool copiesNotes ([[maybe_unused]] juce::ModifierKeys m)
{
   #if JUCE_MAC
    return m.isAltDown();
   #else
    return false;
   #endif
}

/** What a press on an empty place adds. */
struct NewNote
{
    Note note;
    std::optional<Growth> growth;               // if that is where nothing is played yet
    bool isTaken = false;                       // painting leaves this step alone, as a note sounds there
};

/** The note grid: one lane of a pattern, with the others behind it as outlines. NotesPaint.cpp draws it. */
class NotesCanvas final : public juce::Component, public HintSource
{
public:
    NotesCanvas (Workspace&, NotesState&);
    ~NotesCanvas() override;

    Workspace& workspace;
    NotesState& state;
    HeldNote sound;
    Timeline timeline;

    /** The right button on a note or on nothing, where it doesn't delete. */
    std::function<void()> onMenu;
    /** By a drag or the wheel, for a view that shows velocities. */
    std::function<void()> onVelocityChanged;
    /** A double-click on a note that was there before. */
    std::function<void (const Note&, juce::Rectangle<int> area)> onOpenValues;

    const ShownNotes& shown() const             { return state.shown; }
    const NoteList& notes() const               { return state.shown.notes(); }

    juce::Point<float> toContent (juce::Point<float> p) const   { return p.translated (0.0f, (float) state.top()); }
    Ticks timeAt (float x) const                                { return state.axis.toTicks (x); }
    int pitchAt (float y) const                                 { return state.rows.pitchAt (juce::roundToInt (y) + state.top()); }
    Ticks grid (juce::ModifierKeys mods) const                  { return ignoresGrid (mods) ? 0 : state.step (shown().bar()); }

    /** By how many rows a drag that went down by this many pixels goes up. */
    int rowsAbove (float down) const                            { return -juce::roundToInt (std::floor (down / (float) state.rows.height + 0.5f)); }

    /** A place that stays the same when the view scrolls. */
    struct Place { Ticks time = 0; float y = 0.0f; };
    Place placeAt (juce::Point<float> p) const                  { return { timeAt (p.x), toContent (p).y }; }

    enum class Zone { body, start, end };
    struct Hit { const Note* note = nullptr; Zone zone = Zone::body; explicit operator bool() const { return note != nullptr; } };
    Hit hitTest (juce::Point<float>) const;
    std::vector<NoteKey> notesIn (Ticks start, Ticks end, int lowest, int highest) const;
    /** Those that can be seen somewhere on a straight way, and not one that lies under another there. */
    NoteList notesAlong (const NoteList&, Place from, Place to) const;
    Result<NewNote> newNoteAt (juce::Point<float>, juce::ModifierKeys) const;

    void setMarquee (juce::Rectangle<int> area);
    void setOrigins (NoteList);                                 // outlines of where notes were that are being moved
    void setCutLine (std::optional<std::pair<Place, Place>>);
    bool cancelDrag();

    /** After scrolling or zooming. */
    void viewMoved();

    /** Shows what the pointer would do where it is now, after something else than the pointer has changed. */
    void pointAgain();

    /** Marks only the notes that look different from when they were last drawn, and returns which
        part of the width they are in. */
    juce::Range<int> notesChanged();

    /** Moves the view, the drag, the notes and the playhead on, and returns where the playhead is, or -1. */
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

    /** A note of another track, at its time in this pattern. */
    struct Ghost
    {
        int pitch = 0;
        Ticks start = 0, length = 0;
        juce::Colour color;
        bool sharesPattern = false;
        bool operator== (const Ghost&) const = default;
    };

    /** Looks again at what the other tracks play. Returns whether there is anything. */
    bool updateGhosts();
    const std::vector<Ghost>& shownGhosts() const       { return ghosts; }

private:
    /** What was drawn last. Of the other tracks only their outlines, so as a whole. */
    struct Drawn
    {
        int pattern = 0, track = 0;
        Ticks length = 0, playedTo = 0;
        NoteList notes;
        std::vector<bool> selected;                     // one for each note
        notation::ChannelNotes others;
    };

    std::vector<Ghost> ghosts;

    static void drawSlide (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool isSelected);

    /** What the pointer would do here: add a note, or cut one. */
    struct Aim
    {
        std::optional<Note> added, cut;
        Ticks at = 0;                                   // of the cut
        bool operator== (const Aim&) const = default;
    };

    Drawn drawn;
    juce::Rectangle<int> marquee;
    NoteList origins;
    std::optional<std::pair<Place, Place>> cutLine;
    WheelSteps heightSteps;
    std::optional<NoteKey> hovered;
    std::optional<NotePlace> pressed;                   // the note under the first press of a double-click
    struct Pointer { juce::Point<float> position; juce::ModifierKeys mods; };
    std::optional<juce::Point<float>> pressedAt;        // until the pointer goes on from there
    std::optional<Pointer> pointer;                     // while it is over the grid and holds nothing
    Aim aim;
    juce::Time scrolledAt;                              // by touch
    int playheadX = -1;
    PointerReadout tip;
    motion::Steps noteSteps;

    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    bool paints (juce::ModifierKeys m) const            { return state.tool == NoteTool::paint || (state.tool == NoteTool::draw && m.isShiftDown()); }
    juce::Range<double> widthOf (const Note&) const;    // that can be pressed
    juce::Rectangle<float> areaOf (const Note&) const;
    juce::Rectangle<float> areaOf (const NoteMotion::Look&) const;
    void repaintNote (const Note&, int margin = 2);
    void repaintAll (const std::vector<juce::Rectangle<int>>&);
    juce::Rectangle<int> areaOf (const std::pair<Place, Place>&) const;
    void moveNotes (double seconds);
    void setHovered (std::optional<NoteKey>);
    void setAim (Aim);
    void say (const juce::String&, juce::Point<int> at);
    juce::MouseCursor cursorFor (const Hit&) const;

    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintRepeats (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintGhosts (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintNotes (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintAim (juce::Graphics&) const;
    void paintMarks (juce::Graphics&, juce::Rectangle<int> visible) const;
};
}
