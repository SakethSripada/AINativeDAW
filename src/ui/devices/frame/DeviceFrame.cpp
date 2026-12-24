#include "DeviceFrame.h"

namespace daw::ui
{
namespace
{
void collectSettings (const juce::Component& parent, std::vector<std::string>& ids)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        if (const auto* control = dynamic_cast<const ParameterControl*> (child)) ids.push_back (control->id);
        collectSettings (*child, ids);
    }
}

/** What the footer has isn't needed a second time in a view that was made for the chain. */
void hideSettings (juce::Component& parent, const std::vector<std::string_view>& ids)
{
    for (auto* child : parent.getChildren())
    {
        if (const auto* control = dynamic_cast<const ParameterControl*> (child); control != nullptr && std::ranges::count (ids, control->id) > 0) child->setVisible (false);
        hideSettings (*child, ids);
    }
}
}

DeviceFrame::DeviceFrame (Workspace& w, const DeviceItem& d)
    : workspace (w), item (d), look (DeviceLook::of (d.type)), device (w, d.number), header (w, d, DeviceHeader::Form::window), footer (std::make_unique<DeviceFooter> (device)), view (createDeviceView (w, d))
{
    setOpaque (true);
    setTitle (item.name);
    setInterceptsMouseClicks (false, true);
    if (view != nullptr) addAndMakeVisible (*view);
    addAndMakeVisible (header);
    addAndMakeVisible (*footer);
    footer->onPage = [this] (Page p) { setPage (p, true); if (onPageChanged) onPageChanged (p); };
    if (auto* f = face())
    {
        f->setPage (Page::simple);
        f->onPage = footer->onPage;
    }
    else if (view != nullptr) hideSettings (*view, DeviceFooter::settingsOf (device));

    const auto wanted = idealSize();
    setSize (wanted.x, wanted.y);
}

juce::Point<int> DeviceFrame::idealSize() const
{
    if (auto* f = face()) return f->windowSize();
    return { juce::jmax (760, view != nullptr ? view->idealWidth() + 8 : 0), DeviceHeader::windowHeight + DeviceView::height + 74 + DeviceFooter::height };
}

void DeviceFrame::setPage (Page p, bool shouldGlide)
{
    if (shownPage == Page::simple && onSimplePage.empty()) onSimplePage = settingsShown();
    shownPage = p;
    footer->setPage (p);

    if (auto* f = face()) f->setPage (p, shouldGlide);
    else
    {
        if (p == Page::full && full == nullptr)
        {
            full = std::make_unique<FullPage> (std::make_unique<ShownDevice> (workspace, item.number), DeviceFooter::settingsOf (device));
            addAndMakeVisible (*full, 0);
            resized();
        }
        if (full != nullptr) full->setVisible (p == Page::full);
        if (view != nullptr) view->setVisible (p == Page::simple);
    }

    lookForMore();
}

std::vector<std::string> DeviceFrame::settingsShown() const
{
    std::vector<std::string> ids;
    collectSettings (*this, ids);
    return ids;
}

/** A setting that isn't as the device came, and can't be seen here. A view from the chain shows all there is. */
void DeviceFrame::lookForMore()
{
    if (shownPage != Page::simple || face() == nullptr) return;
    if (onSimplePage.empty()) onSimplePage = settingsShown();

    bool found = false;
    for (int i = 0; i < device.numParameters() && ! found; ++i)
        found = device.info (i).id != devices::bypassId && std::abs (device.value (i) - device.info (i).defaultValue) > 1.0e-4f && ! face()->isOnSimplePage (device.info (i).id, onSimplePage);
    footer->setHasMore (found);
}

void DeviceFrame::refresh()
{
    if (const auto* now = workspace.scene.device (item.number); now != nullptr && (now->isActive != item.isActive || now->name != item.name))
    {
        item = *now;
        header.setItem (item);
        repaint();
    }

    header.refresh();
    footer->refresh();
    if (device.read (values)) lookForMore();
    if (shownPage == Page::full && full != nullptr) full->refresh();
    else if (view != nullptr) view->refresh();
}

bool DeviceFrame::cancelDrag()              { return (view != nullptr && view->cancelDrag()) || (full != nullptr && full->cancelDrag()); }

void DeviceFrame::resized()
{
    auto area = getLocalBounds();
    header.setBounds (area.removeFromTop (DeviceHeader::windowHeight));
    footer->setBounds (area.removeFromBottom (DeviceFooter::height));
    if (view != nullptr) view->setBounds (face() != nullptr ? area : area.reduced (4, 4));
    if (full != nullptr) full->setBounds (area);
}

void DeviceFrame::paint (juce::Graphics& g)         { drawPlate (g, getLocalBounds(), look); }

void DeviceFrame::paintOverChildren (juce::Graphics& g)
{
    if (item.isActive) return;
    g.setColour (color::panel.withAlpha (0.55f));
    g.fillRect (getLocalBounds().withTrimmedTop (DeviceHeader::windowHeight).withTrimmedBottom (DeviceFooter::height));
}
}
