#include "ui/devices/DevicesView.h"
#include "ui/library/Placing.h"
#include "ui/library/Scripts.h"
#include "ui/mixer/MixerStrip.h"

/** What can be dropped from the library on a strip of the mixer and on a chain of devices. */
namespace daw::ui
{
namespace
{
using Where = placing::Place::Where;

int numberBefore (const std::vector<DeviceItem>& chain, int index)      { return index > 0 ? chain[(std::size_t) index - 1].number : 0; }

/** Into the device under the pointer, between two of them, or to the track. */
Drop dropOn (const Workspace& w, const LibraryItems& items, const placing::Place& to, juce::Rectangle<int> device, juce::Rectangle<int> gap, juce::Rectangle<int> whole)
{
    const auto plan = placing::plan (w, items, to);
    const bool isInDevice = to.where == Where::device && scripts::intoDevice (w, items.front(), to.device).has_value();
    const bool isEffect = items.front().role() == LibraryItem::Role::effect;
    return placing::toDrop (plan, isInDevice ? device : isEffect ? gap : whole, whole);
}
}

std::optional<Drop> MixerStrip::dropAt (juce::Point<int> p, const LibraryItems& items)
{
    placing::Place to { Where::chain, channel };
    juce::Rectangle<int> device, gap = getLocalBounds();

    if (const auto over = find (p); over.part == Part::slot || over.part == Part::power)
    {
        to.where = Where::device;
        to.device = devices()[(std::size_t) over.slot].number;
        device = layout().slot (over.slot - firstSlot);
    }

    // Anywhere but on the slots, an effect goes to the end.
    const auto slots = layout().slots;
    const bool isOnSlots = slots.contains (p);
    const int index = isOnSlots ? insertionAt (p) : (int) devices().size();
    to.after = numberBefore (devices(), index);
    if (isOnSlots) gap = slots.withHeight (6).translated (0, (index - firstSlot) * StripLayout::slotStep - 4);
    auto drop = dropOn (workspace, items, to, device, gap, getLocalBounds());
    drop.staysInView = ! items.empty() && items.front().role() == LibraryItem::Role::effect;
    return drop;
}

std::optional<Drop> DevicesView::dropAt (juce::Point<int> p, const LibraryItems& items)
{
    placing::Place to { Where::chain, shownTrack };
    juce::Rectangle<int> device, gap = getLocalBounds();

    if (! panels.empty())
    {
        const auto inChain = chain.getLocalPoint (this, p);
        const auto toView = [&] (juce::Rectangle<int> r) { return getLocalArea (&chain, r); };

        for (auto& panel : panels)
            if (panel->getBounds().contains (inChain))
            {
                to.where = Where::device;
                to.device = panel->number;
                device = toView (panel->getBounds());
            }

        const int index = insertionAt (inChain.x);
        to.after = index > 0 ? panels[(std::size_t) index - 1]->number : 0;
        gap = toView ({ insertionX (index) - 4, padding, 8, chain.getHeight() - 2 * padding });
    }

    return dropOn (workspace, items, to, device, gap, getLocalBounds());
}
}
