#include "DropGuide.h"
#include "ui/library/Placing.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
constexpr int labelHeight = 24, labelInset = 10;
constexpr float ghostAlpha = 0.18f;
}

juce::ScaledImage emptyDragImage()      { return juce::ScaledImage (juce::Image (juce::Image::ARGB, 1, 1, true)); }

std::optional<juce::Rectangle<int>> DropGuide::target() const
{
    return found && found->script.isNotEmpty() ? std::optional (found->area) : std::nullopt;
}

std::optional<Drop> DropGuide::find (juce::Point<int> p, const LibraryItems& items) const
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

void DropGuide::findStrips (juce::Component& c)
{
    for (auto* child : c.getChildren())
    {
        if (! child->isVisible() || child == this) continue;
        if (auto* receiver = dynamic_cast<DropReceiver*> (child))
            if (const auto strip = getLocalArea (child, receiver->newTrackStrip()); ! strip.isEmpty())
            {
                // The names of the tracks and their timeline have one together.
                const auto beside = std::ranges::find (strips, strip.getY(), [] (auto& s) { return s.getY(); });
                if (beside == strips.end()) strips.push_back (strip); else *beside = beside->getUnion (strip);
            }
        findStrips (*child);
    }
}

void DropGuide::move (juce::Point<int> p, const LibraryItems& items)
{
    if (items.empty()) return;
    if (! std::exchange (isDragging, true))
    {
        strips.clear();
        const bool canBeTrack = std::ranges::any_of (items, [] (auto& item) { return item.role() != LibraryItem::Role::effect; });
        if (auto* window = getParentComponent(); window != nullptr && canBeTrack) findStrips (*window);
    }

    const auto before = labelArea();
    found = find (p, items);
    pointer = p;
    const auto problem = found ? juce::String() : placing::problemWith (items);
    text = found ? found->hint : problem.isNotEmpty() ? problem : items.size() == 1 ? items.front().name : juce::String (items.size()) + " files";
    if (before != labelArea() || found) repaint();
}

void DropGuide::end()
{
    fileItems.clear();
    filesSeen.clear();
    if (! std::exchange (isDragging, false)) return;
    found.reset();
    text.clear();
    repaint();
}

bool DropGuide::drop (juce::Point<int> p, const LibraryItems& items)
{
    const auto result = find (p, items);
    end();
    return result && result->script.isNotEmpty() && onDrop && onDrop (*result);
}

const LibraryItems& DropGuide::itemsOf (const juce::StringArray& files)
{
    if (filesSeen != files)
    {
        filesSeen = files;
        fileItems = placing::itemsFrom (files);
    }

    return fileItems;
}

void DropGuide::moveFiles (juce::Point<int> p, const juce::StringArray& files)      { move (p, itemsOf (files)); }

bool DropGuide::dropFiles (juce::Point<int> p, const juce::StringArray& files)
{
    const auto items = itemsOf (files);
    if (items.empty()) return false;
    const bool isDone = drop (p, items);
    if (const auto problem = placing::problemWith (items); problem.isNotEmpty() && onProblem) onProblem (problem);
    return isDone;
}

//==============================================================================
/** Right of the pointer and below it, or on the other side where the window ends. */
juce::Rectangle<int> DropGuide::labelArea() const
{
    if (text.isEmpty()) return {};
    const int width = juce::jmin (getWidth() - 8, (int) std::ceil (textWidth (text, TextStyle::strong)) + 2 * labelInset);
    juce::Rectangle<int> area { pointer.x + 14, pointer.y + 12, width, labelHeight };
    if (area.getRight() > getWidth() - 4) area.setX (juce::jmax (4, pointer.x - width - 8));
    if (area.getBottom() > getHeight() - 4) area.setY (pointer.y - labelHeight - 8);
    return area;
}

void DropGuide::paint (juce::Graphics& g)
{
    if (! isDragging) return;

    for (auto& strip : strips)
    {
        const auto area = strip.toFloat().reduced (2.0f);
        const bool isOver = strip.contains (pointer);
        fillRounded (g, area, isOver ? color::control : color::menu, size::radiusItem);
        g.setColour (isOver ? color::text : color::text2);
        drawText (g, "New track", TextStyle::body, strip.reduced (12, 0));
    }

    if (const auto area = target())
    {
        if (found->isLine) drawPill (g, area->toFloat().withSizeKeepingCentre ((float) area->getWidth(), 3.0f), color::on);
        else
        {
            const auto radius = juce::jlimit (size::radiusItem, size::radiusSheet, (float) juce::jmin (area->getWidth(), area->getHeight()) / 5.0f);
            fillRounded (g, area->toFloat(), color::on.withAlpha (ghostAlpha), radius);
            drawSolidRing (g, area->toFloat(), radius, color::on);
        }
    }

    const auto label = labelArea();
    const bool isRefused = found && found->script.isEmpty();
    drawFloating (g, label.toFloat(), color::menu, size::radiusControl);
    g.setColour (isRefused ? color::mute : color::text);
    drawText (g, text, TextStyle::strong, label.reduced (labelInset, 0));
}
}
