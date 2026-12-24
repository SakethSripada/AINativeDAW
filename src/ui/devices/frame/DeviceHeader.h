#pragma once

#include "ui/devices/frame/PresetBar.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
/** A and B: two states of a device to switch between. */
class CompareSwitch final : public juce::Component, public HintSource, public juce::SettableTooltipClient
{
public:
    explicit CompareSwitch (ShownDevice&);

    void refresh();
    char state() const                                  { return shown; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int width = 44, height = 22;

private:
    ShownDevice& device;
    char shown = 'A';
};

/** The top of a device, the same for all: on or off, its sign and name, the preset, and on the right what concerns
    the window. In the chain it is a little lower and has a menu there. */
class DeviceHeader final : public juce::Component
{
public:
    enum class Form { docked, window };

    DeviceHeader (Workspace&, const DeviceItem&, Form);

    void refresh();                                     // once per frame while it is showing
    void setItem (const DeviceItem&);

    std::function<void()> onClose, onChooseSize;
    void setZoom (double);                              // as the button for the size says it

    PresetBar* presets()                                { return presetBar.get(); }
    CompareSwitch* compare()                            { return compareSwitch.get(); }

    void resized() override;
    void paint (juce::Graphics&) override;

    static constexpr int dockedHeight = 30, windowHeight = 36;

private:
    Workspace& workspace;
    DeviceItem item;
    const Form form;
    const DeviceLook& look;
    std::unique_ptr<ShownDevice> device;                // only for a built-in one
    Button power { "Device on or off", Icon::power }, open { "Open in a window", Icon::openWindow }, menu { "Device menu", Icon::ellipsis },
           zoom { "Size of the window", Icon::chevronDown, "100 %" }, close { "Close the window", Icon::cross };
    std::unique_ptr<PresetBar> presetBar;
    std::unique_ptr<CompareSwitch> compareSwitch;

    bool isDocked() const                               { return form == Form::docked; }
    int nameEnd() const;
};
}
