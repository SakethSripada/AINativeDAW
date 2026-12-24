#pragma once

#include "ui/arrangement/ArrangementCanvas.h"
#include "ui/arrangement/ClipActions.h"
#include "ui/arrangement/SectionStrip.h"
#include "ui/arrangement/SongTimeStrip.h"
#include "ui/arrangement/TrackList.h"
#include "ui/controls/Choice.h"
#include "ui/controls/TimeRuler.h"
#include "ui/controls/ToolRow.h"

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
    void refresh()                          { layoutChanged(); viewMoved(); }

private:
    Workspace& workspace;
    ArrangementState state;
    ArrangementLayout layout;
    LaneValues laneValues;
    ClipActions actions;
    ArrangementCanvas canvas;
    TrackList list;
    SectionStrip sections;
    SongTimeStrip songTime;
    TimeRuler ruler;

    Segmented tools;
    Dropdown snapChoice { "Grid" };
    Button addTrack { "Add sound", Icon::plus, "Add sound", Button::Face::solid };
    Button zoomOut { "Zoom out", Icon::zoomOut }, zoomIn { "Zoom in", Icon::zoomIn };
    ToolRow toolRow;
    juce::ScrollBar vertical { true }, horizontal { false };

    void layoutChanged();
    void updateLimits();
    void viewMoved();
    void showGrid();
    void scrollTo (int y, int bottom);
    void zoom (double factor);
    juce::PopupMenu takesMenu (int clip);
    void showClipMenu (int clip, Ticks at);
    void showRulerMenu (Ticks at);
    int sectionsHeight() const, rulersHeight() const;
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
