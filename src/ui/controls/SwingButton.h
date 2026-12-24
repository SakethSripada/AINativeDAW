#pragma once

#include "ui/controls/Button.h"
#include "ui/support/ShownNotes.h"

namespace daw::ui
{
/** Shows how much the pattern of an editor swings, and opens a menu for the song, the pattern and the current track. */
class SwingButton final : public Button
{
public:
    SwingButton (Workspace&, const ShownNotes&);

    void update();                  // after a change of the pattern or the project
    juce::PopupMenu menu();

private:
    Workspace& workspace;
    const ShownNotes& shown;
};
}
