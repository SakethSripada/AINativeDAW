#pragma once

#include "ui/devices/frame/DeviceFrame.h"
#include "ui/devices/frame/WindowMemory.h"
#include "ui/support/FloatingWindow.h"

namespace daw::ui
{
/** The window of a built-in device. It has a few sizes, all of the same layout, so that nothing jumps about. Dragging
    its lower right corner goes through them, and so does the menu in its header. */
class DeviceWindow final : public FloatingWindow
{
public:
    /** Null if it isn't one of ours. */
    static std::unique_ptr<juce::Component> create (Workspace&, te::Plugin&);

    DeviceFrame& content()                              { return frame; }
    double zoom() const                                 { return shownZoom; }
    void setZoom (double);

    void resized() override                             {}
    void paint (juce::Graphics& g) override             { g.fillAll (color::panel); }
    bool keyPressed (const juce::KeyPress&) override;

private:
    /** The corner to drag. */
    class Corner final : public juce::Component
    {
    public:
        explicit Corner (DeviceWindow& w) : window (w)  { setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;

    private:
        DeviceWindow& window;
    };

    DeviceWindow (Workspace&, const DeviceItem&, te::Plugin&);

    const std::string type;
    DeviceFrame frame;
    Corner corner { *this };
    juce::TooltipWindow tooltips { this };
    double shownZoom = 1.0;

    void refresh() override                             { frame.refresh(); }
    void remember()                                     { WindowMemory::get().set (type, { frame.page(), shownZoom }); }
    void showSizes();
    double largest() const;                             // that fits on the screen
};
}
