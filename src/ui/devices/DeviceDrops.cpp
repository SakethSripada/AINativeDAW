#include "ui/browser/Placing.h"
#include "ui/devices/DevicesView.h"
#include "ui/mixer/MixerStrip.h"

/** What can be dropped from the browser on a strip of the mixer and on a chain of devices. */
namespace daw::ui
{
namespace
{
/** Where a thing goes if it is let go: into the device under it, between two devices, or to the track. */
struct Target
{
    int channel = 0, device = 0, after = 0;
    juce::Rectangle<int> deviceArea, gap, whole;
};

std::optional<Drop> dropOn (const Workspace& w, const Target& to, const BrowserItems& items)
{
    const auto& item = items.front();

    if (auto script = placing::intoDevice (w, to.device, items))
        return Drop { to.deviceArea, (item.kind == BrowserItem::Kind::sound ? "Play " : "Load ") + item.name + " in " + w.scene.device (to.device)->name, std::move (*script) };

    auto script = placing::inChain (w, to.channel, to.after, items);
    if (! script) return {};
    const auto* t = w.scene.track (to.channel);
    const bool isEffect = item.kind != BrowserItem::Kind::sound && ! item.isInstrument;
    return Drop { isEffect ? to.gap : to.whole, describeUse (item, t != nullptr ? t->name : juce::String ("Master"), t == nullptr || t->isGroup), std::move (*script) };
}

int numberBefore (const std::vector<DeviceItem>& chain, int index)      { return index > 0 ? chain[(std::size_t) index - 1].number : 0; }
}

std::optional<Drop> MixerStrip::dropAt (juce::Point<int> p, const BrowserItems& items)
{
    Target to;
    to.channel = channel;
    to.gap = to.whole = getLocalBounds();

    if (const auto over = find (p); over.part == Part::slot || over.part == Part::power)
    {
        to.device = devices()[(std::size_t) over.slot].number;
        to.deviceArea = layout().slot (over.slot - firstSlot);
    }

    // Anywhere but on the slots, an effect goes to the end.
    const auto slots = layout().slots;
    const bool isOnSlots = slots.contains (p);
    const int index = isOnSlots ? insertionAt (p) : (int) devices().size();
    to.after = numberBefore (devices(), index);
    if (isOnSlots) to.gap = slots.withHeight (6).translated (0, (index - firstSlot) * StripLayout::slotStep - 4);
    return dropOn (workspace, to, items);
}

std::optional<Drop> DevicesView::dropAt (juce::Point<int> p, const BrowserItems& items)
{
    if (shownTrack == 0)
    {
        auto script = placing::onNewTracks (workspace, items);
        return script ? std::optional (Drop { getLocalBounds(), "Add " + items.front().name + " on a new track", std::move (*script) }) : std::nullopt;
    }

    Target to;
    to.channel = shownTrack;
    to.gap = to.whole = getLocalBounds();
    if (panels.empty()) return dropOn (workspace, to, items);

    const auto inChain = chain.getLocalPoint (this, p);
    const auto toView = [&] (juce::Rectangle<int> r) { return getLocalArea (&chain, r); };

    for (auto& panel : panels)
        if (panel->getBounds().contains (inChain))
        {
            to.device = panel->number;
            to.deviceArea = toView (panel->getBounds());
        }

    const int index = insertionAt (inChain.x);
    to.after = index > 0 ? panels[(std::size_t) index - 1]->number : 0;
    to.gap = toView ({ insertionX (index) - 4, padding, 8, chain.getHeight() - 2 * padding });
    return dropOn (workspace, to, items);
}
}
