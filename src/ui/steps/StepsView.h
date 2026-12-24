#pragma once

#include "ui/controls/EmptyEditor.h"
#include "ui/controls/PatternBar.h"
#include "ui/controls/SwingButton.h"
#include "ui/controls/ToolRow.h"
#include "ui/controls/VelocityLane.h"
#include "ui/steps/StepsCanvas.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** The step sequencer: rows of steps for the tracks that a pattern plays. */
class StepsView final : public Pane, private Workspace::Listener, private Selection::Listener, private juce::ScrollBar::Listener,
                        private FrameClock::Client
{
public:
    explicit StepsView (Workspace&);
    ~StepsView() override;

    std::function<void (int track)> onRenameTrack;

    bool canPerform (Action) const override;
    void performAction (Action) override;
    bool stepBack() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    StepsCanvas& rows()                 { return canvas; }

private:
    Workspace& workspace;
    PatternActions patternActions;
    StepLayout layout;
    TimeAxis axis;                          // a cell is as many pixels wide as its step has on it
    double scrollY = 0.0, shownScale = 0.0;
    int shownPattern = 0;
    bool isFitted = true;                   // as wide as the view, until the user zooms
    juce::String shownUsage;

    ShownNotes laneNotes { workspace };         // the pattern, and the lane whose velocity is below
    PatternBar patternBar;
    Dropdown lengthChoice { "Length" }, stepChoice { "Step" };
    SwingButton swing;
    ToolRow toolRow;
    StepsCanvas canvas;
    VelocityLane velocity;
    juce::ScrollBar vertical { true }, horizontal { false };
    EmptyState empty;
    juce::Rectangle<int> laneHeader;

    static constexpr int laneHeight = 66, laneGap = 7, scrollBarSize = 12;      // the gap is under the last row

    void update();
    void updateLimits();
    void viewMoved();
    void frame (double seconds) override        { canvas.frame (seconds); }
    void sceneChanged (int parts) override;
    void targetChanged() override           { update(); }
    void marksChanged() override            { canvas.repaint(); }
    float stemOf (Ticks) const;
    void selectionChanged() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
};
}
