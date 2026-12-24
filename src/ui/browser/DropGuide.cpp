#include "DropGuide.h"
#include "ui/browser/Placing.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
std::optional<Drop> DropGuide::find (juce::Point<int> p, const BrowserItems& items) const
{
    auto* window = getParentComponent();

    for (auto* c = window != nullptr ? window->getComponentAt (p) : nullptr; c != nullptr && c != window; c = c->getParentComponent())
        if (auto* receiver = dynamic_cast<DropReceiver*> (c))
        {
            auto drop = receiver->dropAt (c->getLocalPoint (window, p), items);
            if (drop) drop->area = window->getLocalArea (c, drop->area.getIntersection (c->getLocalBounds()));
            return drop;
        }

    return {};
}

void DropGuide::move (juce::Point<int> p, const BrowserItems& items)
{
    auto next = find (p, items);
    const auto areaOf = [] (const std::optional<Drop>& d) { return d ? d->area : juce::Rectangle<int>(); };
    const auto hintOf = [] (const std::optional<Drop>& d) { return d ? d->hint : juce::String ("Nothing to do with it here"); };

    if (! isDragging || areaOf (next) != areaOf (target)) repaint();
    if (onHint && (! isDragging || hintOf (next) != hintOf (target))) onHint (hintOf (next));
    isDragging = true;
    target = std::move (next);
}

void DropGuide::end()
{
    if (! std::exchange (isDragging, false)) return;
    target.reset();
    if (onHint) onHint ({});
    repaint();
}

bool DropGuide::drop (juce::Point<int> p, const BrowserItems& items)
{
    const auto found = find (p, items);
    end();
    return found && placing::run (workspace, found->hint, found->script);
}

void DropGuide::paint (juce::Graphics& g)
{
    if (! isDragging) return;

    {
        juce::Graphics::ScopedSaveState state (g);
        if (target) g.excludeClipRegion (target->area);
        g.fillAll (juce::Colours::black.withAlpha (0.2f));
    }

    if (! target) return;
    const auto area = target->area.toFloat();
    drawSolidRing (g, area, juce::jlimit (size::radiusItem, size::radiusSheet, juce::jmin (area.getWidth(), area.getHeight()) / 5.0f), colour::on);
}
}
