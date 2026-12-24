#pragma once

#include "ui/controls/Meter.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The bottom of a device's window, the same for all: the page on the left, and on the right the level that leaves
    it, its output, and in the corner always the mix. */
class DeviceFooter final : public ControlGroup
{
public:
    explicit DeviceFooter (ShownDevice&);

    /** Those of a device's settings that stand here and so aren't on its pages, in their order. */
    static std::vector<std::string_view> settingsOf (const ShownDevice&);

    std::function<void (Page)> onPage;
    void setPage (Page);
    /** Says that something was changed that only the full page shows. */
    void setHasMore (bool);
    bool hasMore() const                                { return more; }

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

    static constexpr int height = 36;

private:
    Segmented pages { "Page", { { Icon::none, "Simple", "What matters most", {} }, { Icon::none, "Full", "Every setting", {} } } };
    std::vector<std::string> shown;
    int meter = -1;                                     // the place of the output level in the device's table
    Ballistics level;
    juce::Rectangle<int> meterArea;
    int shownPixels = 0;
    bool more = false;
};
}
