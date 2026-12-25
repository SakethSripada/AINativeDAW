#pragma once

#include "ui/arrangement/ArrangementCanvas.h"
#include "ui/arrangement/ClipActions.h"
#include "ui/arrangement/SectionStrip.h"
#include "ui/arrangement/SongTimeStrip.h"
#include "ui/arrangement/ToolChoice.h"
#include "ui/arrangement/TrackList.h"
#include "ui/controls/Choice.h"
#include "ui/controls/TimeRuler.h"
#include "ui/controls/ToolRow.h"
#include "ui/support/PatternActions.h"

namespace daw::ui
{
/** The song: toolbar, track headers, ruler and timeline. */
class ArrangementView final : public Pane, private Workspace::Listener, private Selection::Listener,
                              private juce::ScrollBar::Listener, private FrameClock::Client
{
public:
    explicit ArrangementView (Workspace&);
    ~ArrangementView() override;

    bool canPerform (Action) const override;
    void performAction (Action) override;
    juce::Rectangle<int> titleArea() const override;
    bool stepBack() override;

    /** What is covered by the range set in the ruler, or else by the selected clips. */
    std::optional<TimeRange> selectedRange() const
    {
        const auto clips = actions.extent();
        return clips ? clips : workspace.selection.range();
    }

    void paint (juce::Graphics&) override;
    void resized() override;

    // For tests and pictures.
    juce::PopupMenu clipMenu (int clip, Ticks at);
    ArrangementState& viewState()           { return state; }
    ArrangementCanvas& timeline()           { return canvas; }
    TrackList& trackList()                  { return list; }
    SectionStrip& sectionStrip()            { return sections; }
    SongTimeStrip& songTimeStrip()          { return songTime; }

    /** Scrolls, and zooms out if needed, until a part of the song is in view. */
    void reveal (TimeRange);
    void reveal (const Destination&) override;

    /** Shows or hides the automation of a track, a group or the master. */
    void toggleAutomation (int channel);
    void showAutomation (const AutomationKey&);
    /** Opens its name for typing, if its row is in view. */
    void nameTrack (int track);

    void refresh()                          { layoutChanged(); viewMoved(); }

private:
    Workspace& workspace;
    PatternActions patternActions { workspace };
    ArrangementState state;
    ArrangementLayout layout;
    LaneValues laneValues;
    ClipActions actions;
    ArrangementCanvas canvas;
    TrackList list;
    SectionStrip sections;
    SongTimeStrip songTime;
    TimeRuler ruler;

    ToolChoice tools;
    Dropdown snapChoice { "Grid" };
    Button write { "Write automation while playing", Icon::automation, "Write" };
    Button addTrack { "Add sound", Icon::plus, "Add sound", Button::Face::solid };
    Button soloOff { "Hear all tracks", Icon::none, "Solo off", Button::Face::solid };
    motion::Steps rowSteps;
    Button zoomOut { "Zoom out", Icon::zoomOut }, zoomIn { "Zoom in", Icon::zoomIn };
    ToolRow toolRow;
    juce::ScrollBar vertical { true }, horizontal { false };
    Button snap { "Snap to the grid", Icon::magnet };
    Ticks gridBeforeOff = adaptiveGrid;

    void layoutChanged();
    void updateLimits();
    void viewMoved();
    void showGrid();
    void showSolo();
    void rowsMoved();
    void rememberView();
    void setGrid (Ticks);
    void scrollTo (int y, int bottom);
    void zoom (double factor);
    bool performOnPoints (Action);
    juce::PopupMenu takesMenu (int clip);
    void addClipChoices (juce::PopupMenu&);
    void showClipMenu (int clip, Ticks at);
    void showRulerMenu (Ticks at);
    int rulersHeight() const;
    void askForPatternName (int pattern);
    void updateGrids();

    void sceneChanged (int parts) override;
    void targetChanged() override           { canvas.repaint(); }
    void toolChanged() override;
    void marksChanged() override;
    void selectionChanged() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void frame (double) override;
};
}
