#pragma once

#include "ui/arrangement/ArrangementCanvas.h"
#include "ui/controls/ValueControl.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
/** What drags in a lane have in common: the curve from before, and the open gesture. */
class LaneDrag : public CanvasDrag
{
public:
    LaneDrag (LaneEditor& e, AutomationKey k) : editor (e), key (std::move (k))
    {
        if (const auto* item = editor.workspace.scene.curve (key)) before = item->points;
    }

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }

    Edges edges() const override                { return Edges::sideways; }

protected:
    LaneEditor& editor;
    const AutomationKey key;
    std::vector<AutomationPoint> before;
    juce::String text;

    void show (const std::vector<AutomationPoint>& points)
    {
        if (! change) change.emplace (editor.workspace, "Automation");
        if (const auto done = change->update<commands::AutomationDraw> ({ { key.ref, key.property }, points }); ! done) editor.workspace.report (done.error());
    }

    bool hasChanged() const                     { return change.has_value(); }
    void describe (const AutomationPoint& p)    { text = "Bar " + barText (editor.workspace.scene, p.at) + ", " + editor.textFor (key, p.level); }

    /** How far the pointer has gone up since the press, as part of the range. */
    float climb (const juce::MouseEvent& e)     { return (float) (fine.move ((e.mouseDownPosition.y - e.position.y) / wholeRange * scale, e.mods.isShiftDown()) - 0.5) / (float) scale; }

private:
    static constexpr float wholeRange = 30.0f;  // the pointer's height for all of a value
    static constexpr double scale = 0.25;       // FineDrag stays within 0 to 1, and a drag can go both ways
    std::optional<ProjectDrag> change;
    FineDrag fine = [] { FineDrag f; f.begin (0.5); return f; }();
};
}
