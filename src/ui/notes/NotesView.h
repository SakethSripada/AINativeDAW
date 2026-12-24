#pragma once

#include "ui/audio/AudioView.h"
#include "ui/controls/EmptyState.h"
#include "ui/controls/PatternBar.h"
#include "ui/controls/SwingButton.h"
#include "ui/controls/TimeRuler.h"
#include "ui/controls/VelocityLane.h"
#include "ui/notes/KeyStrip.h"
#include "ui/notes/NoteActions.h"
#include "ui/notes/NotesCanvas.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** The piano roll, or the settings of the selected audio clip. */
class NotesView final : public Pane, private Workspace::Listener, private Selection::Listener, private juce::ScrollBar::Listener, private FrameClock::Client
{
public:
    explicit NotesView (Workspace&);
    ~NotesView() override;

    bool canPerform (Action) const override;
    void performAction (Action) override;
    bool stepBack() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (bool isAudio)> onContentChanged;

    AudioView& audioView()          { return audio; }
    NotesState& viewState()         { return state; }
    NotesCanvas& grid()             { return canvas; }

private:
    Workspace& workspace;
    NotesState state;
    PatternActions patternActions;
    NoteActions noteActions;

    PatternBar patternBar;
    Dropdown laneChoice { "Track" }, snapChoice { "Grid" }, keyChoice { "Key" };
    Segmented tools;
    Button fold { "Fold to scale", Icon::none, "Fold to scale", Button::Face::solid }, ghosts { "Show other tracks", Icon::none, "Ghosts", Button::Face::solid },
           quantize { "Quantize", Icon::none, "Quantize", Button::Face::solid },
           noteTools { "Note tools", Icon::none, "Tools", Button::Face::solid };
    SwingButton swing;
    NotesCanvas canvas;
    TimeRuler ruler;
    KeyStrip keys;
    VelocityLane velocity;
    juce::ScrollBar vertical { true }, horizontal { false };
    EmptyState empty;
    AudioView audio;
    juce::Rectangle<int> magnetArea;
    int shownPattern = -1, shownChannel = -1;
    Ticks shownLength = -1;

    /** What is looked at: the pitch in the middle, and how far down its row the middle is. Pixels
        from the top would lead elsewhere once the rows are higher or folded. */
    struct Place { TimeAxis axis; int pitch = 60; double inside = 0.5; int rowHeight = 1; };
    Place placeNow() const;
    double scrollTo (const Place&) const;

    /** Where each lane of each pattern was looked at last, by pattern and track. */
    std::map<std::pair<int, int>, Place> places;
    bool needsFit = true;

    static constexpr int keysWidth = 64, rulerHeight = 24, laneHeight = 84;
    static constexpr int laneLead = 5;          // the lane starts below the keys, so that the dot of the first note is whole

    const PatternItem* pattern() const      { return workspace.scene.pattern (workspace.selection.pattern()); }
    void update();
    void updateAudio();
    void rebuildRows();
    Place wholePattern() const;
    void updateLimits();
    void viewMoved();
    void showGrid();
    void notesChanged();
    void locate (Ticks);

    void sceneChanged (int parts) override;
    void marksChanged() override            { canvas.repaint(); }
    void toolChanged() override;
    void selectionChanged() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void frame (double) override;
};
}
