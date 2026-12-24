#pragma once

#include "ui/controls/Button.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Shows how much the open pattern swings, and opens a menu for the song, the pattern and the current track. */
class SwingButton final : public Button
{
public:
    explicit SwingButton (Workspace&);

    void update();                  // after a change of the pattern or the project
    juce::PopupMenu menu();

private:
    Workspace& workspace;
};
}
