#pragma once

#include "ui/notes/NotesState.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The note grid: one lane of a pattern, with the others behind it as outlines. */
class NotesCanvas final : public juce::Component, public HintSource, public FrameClock::Client
{
public:
    NotesCanvas (Workspace&, NotesState&);
    ~NotesCanvas() override;

    std::function<void()> onViewMoved;

    Workspace& workspace;
    NotesState& state;

    const PatternItem* pattern() const          { return workspace.scene.pattern (workspace.selection.pattern()); }
    const NoteList& notes() const;              // of the lane being edited

    juce::Point<float> toContent (juce::Point<float> p) const   { return p.translated (0.0f, (float) state.scrollY); }
    Ticks timeAt (float x) const                                { return state.axis.toTicks (x); }
    int pitchAt (float y) const                                 { return state.rows.pitchAt (juce::roundToInt (y) + state.scrollY); }
    Ticks grid (juce::ModifierKeys mods) const                  { return mods.isAltDown() ? 0 : state.grid; }

    enum class Zone { body, start, end };
    struct Hit { const Note* note = nullptr; Zone zone = Zone::body; explicit operator bool() const { return note != nullptr; } };
    Hit hitTest (juce::Point<float>) const;
    std::vector<NoteKey> notesIn (Ticks start, Ticks end, int lowest, int highest) const;

    void setMarquee (juce::Rectangle<int> area);
    bool cancelDrag();

    void paint (juce::Graphics&) override;
    void frame (double) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::unique_ptr<CanvasDrag> drag;
    juce::Rectangle<int> marquee;
    std::optional<NoteKey> hovered;
    int playheadX = -1;

    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    juce::Rectangle<float> areaOf (const Note&) const;
    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintGhosts (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintNotes (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintMarks (juce::Graphics&, juce::Rectangle<int> visible) const;
};
}
