#pragma once

#include "ui/arrangement/ArrangementCanvas.h"

namespace daw::ui
{
/** What these drags have in common: the canvas, its project, and the open gesture. */
class ArrangementDrag : public CanvasDrag
{
public:
    explicit ArrangementDrag (ArrangementCanvas& c) : canvas (c), workspace (c.workspace) {}

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }

protected:
    ArrangementCanvas& canvas;
    Workspace& workspace;
    std::optional<ProjectDrag> change;
    juce::String text;

    const Scene& scene() const                                  { return workspace.scene; }
    notation::Position positionOf (Ticks t) const               { return workspace.session.project().toPosition (t); }
    Ticks timeAt (const juce::MouseEvent& e) const              { return canvas.state.axis.toTicks (e.position.x); }
    void begin (const char* label)                              { if (! change) change.emplace (workspace, label); }

    ArrangementLayout::Hit hitAt (const juce::MouseEvent& e) const
    {
        return canvas.layout.hitTest (canvas.toContent (e.getPosition()), canvas.state.axis);
    }

    template <class Outcome>
    void check (const Outcome& outcome)                         { if (! outcome) workspace.report (outcome.error()); }
};

inline std::vector<ClipRef> refsOf (const std::vector<int>& numbers)
{
    std::vector<ClipRef> refs;
    for (int n : numbers) refs.push_back ({ n });
    return refs;
}
}
