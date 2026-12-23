#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Actions.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The edit actions as they apply to the selected clips: clipboard, slicing, moving by keys. */
class ClipActions
{
public:
    ClipActions (Workspace& w, ArrangementState& s) : workspace (w), state (s) {}

    bool canPerform (Action) const;
    void perform (Action);

    /** Cuts the selected clips at a time, or all clips there if none is selected. */
    void splitAt (Ticks);

    /** The first and last tick covered by the selected clips. */
    std::optional<TimeRange> extent() const;

private:
    struct Copied { int pattern = 0; Ticks start = 0, length = 0, offset = 0; bool mute = false; };

    Workspace& workspace;
    ArrangementState& state;
    std::vector<Copied> clipboard;
    Ticks clipboardStart = 0;

    std::vector<const ClipItem*> selected() const;
    std::vector<ClipRef> refs() const;
    void copy();
    void paste();
    void duplicate();
    void nudge (Ticks);
    void resize (Ticks);
    void toggleMute();
};
}
