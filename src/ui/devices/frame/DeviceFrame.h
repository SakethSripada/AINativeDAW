#pragma once

#include "ui/devices/frame/DeviceFooter.h"
#include "ui/devices/frame/DeviceHeader.h"
#include "ui/devices/frame/FullPage.h"

namespace daw::ui
{
/** A device as its window shows it: header, one of two pages, footer. A device with a face lays out its own pages.
    Any other has the view that it has in the chain, and behind it a page made from its table of settings. */
class DeviceFrame final : public juce::Component, public Ground
{
public:
    DeviceFrame (Workspace&, const DeviceItem&);

    juce::Point<int> idealSize() const;                 // at 100 %

    void refresh();                                     // once per frame while it is showing
    void setPage (Page, bool shouldGlide = false);
    Page page() const                                   { return shownPage; }
    DeviceHeader& top()                                 { return header; }
    DeviceFooter& bottom()                              { return *footer; }
    DeviceView* simplePage() const                      { return view.get(); }
    bool cancelDrag();

    /** Every setting that can be changed on the page shown now, with those of the footer and once for each control. */
    std::vector<std::string> settingsShown() const;

    std::function<void (Page)> onPageChanged;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    juce::Colour colorAt (int y) const override         { return look.plateAt (((float) y + 0.5f) / (float) juce::jmax (1, getHeight())); }

private:
    Workspace& workspace;
    DeviceItem item;
    const DeviceLook& look;
    ShownDevice device;
    DeviceHeader header;
    std::unique_ptr<DeviceFooter> footer;
    std::unique_ptr<DeviceView> view;
    std::unique_ptr<FullPage> full;                     // made when it is asked for, and only for a device without a face
    Page shownPage = Page::simple;
    std::vector<std::string> onSimplePage;
    std::vector<float> values;

    DeviceFace* face() const                            { return dynamic_cast<DeviceFace*> (view.get()); }
    void lookForMore();
};
}
