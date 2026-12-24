#pragma once

#include "ui/notes/NotesState.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/timeline/Timeline.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The note grid: one lane of a pattern, with the others behind it as outlines. */
class NotesCanvas final : public juce::Component, public HintSource, private Hints::Listener
{
public:
    NotesCanvas (Workspace&, NotesState&);
    ~NotesCanvas() override                     { workspace.hints.removeListener (this); }

    Workspace& workspace;
    NotesState& state;
    Timeline timeline;

    const PatternItem* pattern() const          { return workspace.scene.pattern (workspace.selection.pattern()); }
    const NoteList& notes() const;              // of the lane being edited

    juce::Point<float> toContent (juce::Point<float> p) const   { return p.translated (0.0f, (float) state.top()); }
    Ticks timeAt (float x) const                                { return state.axis.toTicks (x); }
    int pitchAt (float y) const                                 { return state.rows.pitchAt (juce::roundToInt (y) + state.top()); }
    Ticks grid (juce::ModifierKeys mods) const                  { return mods.isAltDown() ? 0 : state.step (bar()); }
    Ticks bar() const                                           { return workspace.scene.barIn (workspace.selection.pattern()); }

    enum class Zone { body, start, end };
    struct Hit { const Note* note = nullptr; Zone zone = Zone::body; explicit operator bool() const { return note != nullptr; } };
    Hit hitTest (juce::Point<float>) const;
    int patternNumber() const                                   { return workspace.selection.pattern(); }
    NoteKey keyOf (const Note& n) const                         { return { patternNumber(), state.channel, n.start, n.pitch }; }
    std::vector<NoteKey> selected() const                       { return workspace.selection.notesIn (patternNumber(), state.channel); }
    std::vector<NoteKey> notesIn (Ticks start, Ticks end, int lowest, int highest) const;

    void setMarquee (juce::Rectangle<int> area);
    bool cancelDrag();

    /** After scrolling or zooming. */
    void viewMoved();

    /** Marks only the notes that look different from when they were last drawn, and returns which
        part of the width they are in. */
    juce::Range<int> notesChanged();

    /** Moves the view, the drag and the playhead on, and returns where the playhead is, or -1. */
    int frame (double seconds);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent& e, float factor) override        { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    /** What was drawn last. Of the other tracks only their outlines, so as a whole. */
    struct Drawn
    {
        int pattern = 0, channel = 0;
        Ticks length = 0;
        std::vector<std::pair<Note, bool>> notes;       // and whether each is selected
        notation::ChannelNotes others;
    };

    Drawn drawn;
    juce::Rectangle<int> marquee;
    double heightRest = 0.0;                            // of a touchpad's zoom, too little for a pixel
    std::optional<NoteKey> hovered;
    int playheadX = -1;
    PointerReadout tip;                                 // says how to remove the note it is at

    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    juce::Rectangle<float> areaOf (const Note&) const;
    void setHovered (std::optional<NoteKey>);
    void hintChanged() override;
    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintGhosts (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintNotes (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintMarks (juce::Graphics&, juce::Rectangle<int> visible) const;
};
}
