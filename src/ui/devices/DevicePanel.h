#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/HeldDrag.h"

namespace daw::ui
{
/** One device in the chain: a header with its name and switches, and its view below. */
class DevicePanel final : public juce::Component, public HintSource
{
public:
    static constexpr int headerHeight = 27;

    DevicePanel (Workspace&, const DeviceItem&);

    const int number;

    std::function<void (juce::Point<int> screenPosition)> onDrag;      // of the header
    std::function<void (juce::ModifierKeys)> onDrop;

    void update();                          // after the project or selection changed
    void refresh()                          { if (view != nullptr) view->refresh(); }
    bool cancelDrag();
    int idealWidth() const;
    DeviceView* body() const                { return view.get(); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    /** Selects the device when any control inside is pressed. */
    struct Presses final : public juce::MouseListener
    {
        explicit Presses (DevicePanel& p) : panel (p) {}
        void mouseDown (const juce::MouseEvent&) override       { panel.select(); }
        DevicePanel& panel;
    };

    Workspace& workspace;
    DeviceItem item;
    Button power { "Device on or off", Icon::power }, open { "Open window", Icon::openWindow }, presets { "Presets", Icon::chevronDown, "Presets" }, menu { "Device menu", Icon::ellipsis };
    std::unique_ptr<DeviceView> view;
    Presses presses { *this };
    bool isSelected = false;
    HeldDrag drag;                          // of the header

    void select();
};
}
