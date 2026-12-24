#pragma once

#include "ui/modulation/ModulatorPanel.h"
#include "ui/modulation/SoundPanel.h"

namespace daw::ui
{
/** Stands before the devices of a track: its sound, and beside that the modulator that was chosen. Dragging a source
    from here outlines every control of the root that it can move, and dropping it there connects them. */
class ModulationPane final : public juce::Component
{
public:
    /** The root holds this and the devices. */
    ModulationPane (Workspace&, juce::Component& root);

    std::function<void (juce::Point<int> screenPosition)> onDragMoved;     // to scroll at the edges
    std::function<void()> onWidthChanged;

    /** After the project or the track changed. */
    void show (int channel);
    void refresh();                         // once per frame
    bool cancelDrag();
    bool stepBack();                        // closes the modulator, or takes back a drag

    void choose (int modulator);            // 0 for none

    SoundPanel& sound()                     { return soundPanel; }
    ModulatorPanel* chosen() const          { return editor.get(); }

    /** For so much room in the root. */
    int widthFor (int available);
    void resized() override;

private:
    Workspace& workspace;
    juce::Component& root;
    int channel = 0, dragged = 0;
    SoundPanel soundPanel;
    std::unique_ptr<ModulatorPanel> editor;
    RouteOverlay overlay;

    void drag (int modulator, juce::Point<int> screenPosition);
    void drop();
};
}
