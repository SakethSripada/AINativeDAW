#pragma once

#include "ui/audio/AudioView.h"
#include "ui/audio/RecordPanel.h"
#include "ui/controls/EmptyEditor.h"
#include "ui/controls/PatternBar.h"
#include "ui/controls/SwingButton.h"
#include "ui/controls/ToolRow.h"
#include "ui/controls/TimeRuler.h"
#include "ui/controls/VelocityLane.h"
#include "ui/notes/HiddenNotes.h"
#include "ui/notes/KeyStrip.h"
#include "ui/notes/NoteActions.h"
#include "ui/notes/NotesCanvas.h"
#include "ui/notes/NotesPlace.h"
#include "ui/notes/VelocityHeader.h"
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

    void reveal (const Destination&) override;

    std::function<void (bool isAudio)> onContentChanged;

    AudioView& audioView()          { return audio; }
    RecordPanel& recordPanel()      { return recorder; }
    NotesState& viewState()         { return state; }
    NotesCanvas& grid()             { return canvas; }

private:
    Workspace& workspace;
    NotesState state { workspace };
    PatternActions patternActions;
    NoteActions noteActions;

    PatternBar patternBar;
    Dropdown laneChoice { "Track" }, snapChoice { "Grid" }, keyChoice { "Key" };
    Segmented tools;
    Button fold { "Fold to scale", Icon::none, "Fold to scale", Button::Face::solid }, ghosts { "Show other tracks", Icon::none, "Ghosts", Button::Face::solid },
           quantize { "Quantize", Icon::none, "Quantize", Button::Face::solid },
           noteTools { "Note tools", Icon::none, "Tools", Button::Face::solid }, listen { "Hear notes while writing", Icon::headphones };
    SwingButton swing;
    ToolRow toolRow;
    NotesCanvas canvas;
    TimeRuler ruler;
    KeyStrip keys;
    VelocityLane velocity;
    VelocityHeader velocityHeader;
    HiddenNotes above { true }, below { false };
    juce::ScrollBar vertical { true }, horizontal { false };
    EmptyState empty;
    AudioView audio;
    RecordPanel recorder;
    int shownPattern = 0, shownTrack = 0;
    std::pair<Ticks, Ticks> shownEnds;          // of the pattern and of the clip
    bool rowsAreOld = false;                    // changed during a drag, which needs them where they are

    /** What is looked at: the pitch in the middle, and how far down its row the middle is. Pixels
        from the top would lead elsewhere once the rows are higher or folded. */
    struct Place { TimeAxis axis; int pitch = 60; double inside = 0.5; int rowHeight = 1; };
    Place placeNow() const;
    double scrollTo (const Place&) const;

    /** Where each lane of each pattern was looked at last, by pattern and track. */
    std::map<std::pair<int, int>, Place> places;
    bool needsPlace = true;
    std::optional<Ticks> wanted;                // a time to look at, once there is a view

    /** The velocity lane slides over the grid, which gets its new height once and not in every frame. */
    std::optional<bool> chosenOpen;             // unless chosen, it is open where there is room
    int laneHeight = 56;                        // when it is open
    int laneSpace = VelocityLane::foldedHeight; // that the grid leaves for it
    motion::Glide laneTop { (double) VelocityLane::foldedHeight };      // above the bottom
    motion::Steps laneSteps;

    static constexpr int keysWidth = 64, rulerHeight = 24;
    static constexpr int leastLane = 40, mostLane = 200, roomForLane = 400;
    static constexpr int laneLead = 5;          // the lane starts below the keys, so that the dot of the first note is whole

    void update();
    void updateAudio();
    void updateTools();
    void rebuildRows();
    NotesToShow whatToShow() const;
    void look (NotesPlace);
    void lookAt (Ticks);
    void setTool (NoteTool);
    bool isLaneOpen() const                 { return chosenOpen.value_or (getHeight() >= roomForLane); }
    void openLane (bool);
    void setLaneHeight (int);
    void placeLane();
    void placeGrid (bool keepsMiddle);
    void updateHidden();
    void showMenu();
    void updateLimits();
    void viewMoved();
    void showGrid();
    void notesChanged();
    void locate (Ticks);

    void sceneChanged (int parts) override;
    void targetChanged() override           { update(); }
    void recordingChanged() override        { updateAudio(); }
    void marksChanged() override            { canvas.repaint(); }
    void selectionChanged() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void frame (double) override;
};
}
