#include "Targets.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
/** `visible` is the part of the root that nothing on the way down has cut off. */
void collect (juce::Component& root, juce::Component& parent, juce::Rectangle<int> visible, std::vector<ShownTarget>& found)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        const auto area = root.getLocalArea (child, child->getLocalBounds()).getIntersection (visible);
        if (area.isEmpty()) continue;

        if (const auto* target = dynamic_cast<ModulationTarget*> (child))
            if (auto key = target->modulationKey(); key && child->isEnabled()) found.push_back ({ child, std::move (*key), area });

        collect (root, *child, area, found);
    }
}
}

std::vector<ShownTarget> targetsIn (juce::Component& root)
{
    std::vector<ShownTarget> found;
    collect (root, root, root.getLocalBounds(), found);
    return found;
}

void RouteOverlay::show (std::vector<ShownTarget> list, juce::Point<int> pointer, const juce::String& source, juce::Colour colour,
                         const std::function<juce::String (const AutomationKey&)>& describe)
{
    targets = std::move (list);
    tint = colour;
    over = -1;
    for (std::size_t i = 0; i < targets.size(); ++i) if (targets[i].area.contains (pointer)) over = (int) i;

    text = over >= 0 ? source + ": " + describe (targets[(std::size_t) over].key) : source;
    label = juce::Rectangle<int> (juce::roundToInt (textWidth (text, TextStyle::small)) + 12, 18)
                .withPosition (pointer.translated (12, 12)).constrainedWithin (getLocalBounds());
    setVisible (true);
    toFront (false);
    repaint();
}

std::optional<AutomationKey> RouteOverlay::target() const
{
    return over >= 0 ? std::optional (targets[(std::size_t) over].key) : std::nullopt;
}

void RouteOverlay::paint (juce::Graphics& g)
{
    for (std::size_t i = 0; i < targets.size(); ++i)
        drawSolidRing (g, targets[i].area.toFloat().withTrimmedTop (-1.0f).withTrimmedBottom (-2.0f).reduced (1.0f, 0.0f), size::radiusControl, (int) i == over ? tint : tint.withAlpha (0.35f));

    drawRaised (g, label.toFloat(), tint == colour::on ? shade::onFace : shade::of (tint), size::radiusItem);
    g.setColour (colour::ink);
    drawText (g, text, TextStyle::small, label, juce::Justification::centred);
}
}
