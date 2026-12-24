#pragma once

#include "ui/controls/EmptyState.h"
#include "ui/controls/PatternBar.h"
#include "ui/controls/SwingButton.h"
#include "ui/controls/VelocityLane.h"
#include "ui/steps/StepsCanvas.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** The step sequencer: rows of steps for the tracks that a pattern plays. */
class StepsView final : public Pane, private Workspace::Listener, private Selection::Listener, private juce::ScrollBar::Listener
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
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    StepsCanvas& rows()                 { return canvas; }

private:
    Workspace& workspace;
    PatternActions patternActions;
    StepLayout layout;
    int scrollX = 0, shownPattern = -1;

    PatternBar patternBar;
    Dropdown lengthChoice { "Length" }, stepChoice { "Step" };
    SwingButton swing;
    StepsCanvas canvas;
    juce::Viewport viewport;
    VelocityLane velocity;
    juce::ScrollBar horizontal { false };
    EmptyState empty;
    juce::Rectangle<int> lengthLabel, stepLabel, laneHeader;

    static constexpr int laneHeight = 66, laneGap = 7;      // the gap is under the last row

    void update();
    void sceneChanged (int parts) override;
    void marksChanged() override            { canvas.repaint(); }
    float stemOf (Ticks) const;
    void selectionChanged() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
};
}
