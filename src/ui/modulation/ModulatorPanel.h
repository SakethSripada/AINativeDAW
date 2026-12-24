#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/modulation/TargetList.h"
#include "ui/support/HeldDrag.h"

namespace daw::ui
{
/** One modulator: its shape and settings, and what it moves. Its name in the header can be dragged like its chip. */
class ModulatorPanel final : public juce::Component, public HintSource
{
public:
    ModulatorPanel (Workspace&, int modulator);
    ~ModulatorPanel() override;

    const int number;
    std::function<void()> onClose;
    std::function<void (juce::Point<int> screenPosition)> onDrag;
    std::function<void()> onDrop;

    void refresh();                         // once per frame
    void update();                          // after the project changed
    bool cancelDrag();

    /** Settings and targets side by side, or where there is little room in turns. */
    int idealWidth (bool isNarrow) const;
    void setNarrow (bool);

    TargetList& targets()                   { return list; }
    DeviceView& settings()                  { return *body; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override       { drag.press(); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    class Settings;

    Workspace& workspace;
    juce::String name;
    juce::Colour tint;
    std::unique_ptr<DeviceView> body;
    TargetList list;
    Segmented page { "What to show", { { Icon::none, "Settings", "Its settings" }, { Icon::none, "Moves", "What it moves" } } };
    Button menu { "Menu", Icon::ellipsis }, close { "Close", Icon::cross };
    bool isMacro = false, isNarrow = false;
    HeldDrag drag;                          // of the header
};
}
