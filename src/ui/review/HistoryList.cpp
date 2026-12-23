#include "HistoryList.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
constexpr int lineHeight = 16, smallLineHeight = 15, detailInset = 22, buttonWidth = 44, maxLines = 200, plateInset = 4;

juce::String timeText (juce::Time time)
{
    const auto today = juce::Time::getCurrentTime();
    const bool isToday = time.getYear() == today.getYear() && time.getDayOfYear() == today.getDayOfYear();
    return isToday ? time.formatted ("%H:%M") : juce::String (time.getDayOfMonth()) + time.formatted (time.getYear() == today.getYear() ? " %b" : " %b %Y");
}

juce::String stepsText (int number)     { return number == 1 ? juce::String ("change") : juce::String (number) + " changes"; }
}

void HistoryList::update (int width)
{
    steps = review.history (isOnlyAgents);
    if (hovered >= (int) steps.size()) hovered = -1;
    details.clear();
    script.clear();

    if (const int row = openRow(); row >= 0)
    {
        const int textWidth = width - detailInset - size::inset;
        for (auto& line : review.describe (steps[(std::size_t) row])) details.addArray (wrapText (line, TextStyle::small, textWidth, 3));
        for (auto& line : juce::StringArray::fromLines (review.scriptOf (steps[(std::size_t) row]).trimEnd()))
            script.addArray (line.isEmpty() ? juce::StringArray ("") : wrapText (line, TextStyle::small, textWidth - 8, 6));

        for (auto* lines : { &details, &script })
            if (lines->size() > maxLines) { lines->removeRange (maxLines, lines->size()); lines->add ("..."); }
    }

    setSize (width, top ((int) steps.size()));
    repaint();
}

void HistoryList::setOnlyAgents (bool should)
{
    isOnlyAgents = should;
    update (getWidth());
}

int HistoryList::openRow() const
{
    for (int i = 0; open != 0 && i < (int) steps.size(); ++i) if (steps[(std::size_t) i].number == open) return i;
    return -1;
}

int HistoryList::openHeight() const
{
    return details.size() * smallLineHeight + (script.isEmpty() ? 0 : script.size() * smallLineHeight + 18) + 10;
}

int HistoryList::top (int row) const
{
    const int above = openRow();
    return row * rowHeight + (above >= 0 && row > above ? openHeight() : 0);
}

int HistoryList::rowAt (int y) const
{
    for (int i = juce::jmin (y / rowHeight, (int) steps.size() - 1); i >= 0; --i) if (y >= top (i)) return y < top (i + 1) ? i : -1;
    return -1;
}

juce::Rectangle<int> HistoryList::buttonArea (int row) const
{
    return { getWidth() - size::inset - buttonWidth, top (row) + (rowHeight - 20) / 2, buttonWidth, 20 };
}

void HistoryList::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const int opened = openRow();

    for (int i = juce::jmax (0, rowAt (clip.getY())); i < (int) steps.size() && top (i) < clip.getBottom(); ++i)
    {
        const auto& step = steps[(std::size_t) i];
        const auto area = juce::Rectangle<int> (0, top (i), getWidth(), rowHeight);

        const auto plate = area.withBottom (top (i + 1)).reduced (plateInset, 0).toFloat();
        if (i == opened)        drawRaised (g, plate, shade::row, size::radiusControl);
        else if (i == hovered)  fillRounded (g, plate, colour::raised, size::radiusControl);
        const auto quiet = step.isUndone ? colour::textOff : i == opened ? colour::text2 : colour::text3;

        const bool hasButton = i == hovered && step.undos + step.redos > 0;
        auto text = area.withTrimmedLeft (size::inset).withTrimmedRight (hasButton ? size::inset + buttonWidth + 8 : size::inset).reduced (0, 4);
        auto first = text.removeFromTop (lineHeight);

        if (! hasButton)
        {
            const auto time = timeText (step.time);
            g.setColour (quiet);
            drawText (g, time, TextStyle::small, first.removeFromRight ((int) textWidth (time, TextStyle::small) + 8), juce::Justification::centredRight);
        }

        g.setColour (step.isUndone ? colour::textOff : colour::text);
        drawText (g, step.label, TextStyle::body, first);
        g.setColour (quiet);
        auto detail = i == opened ? juce::String() : review.describe (step).joinIntoString (", ");
        if (step.isUndone) detail = "undone";
        drawText (g, step.author + (detail.isEmpty() ? juce::String() : juce::String::fromUTF8 ("  \xc2\xb7  ") + detail), TextStyle::small, text);

        if (hasButton)
        {
            const auto button = buttonArea (i);
            drawRaised (g, button.toFloat(), isOverButton ? shade::faceHover : shade::face, size::radiusControl);
            g.setColour (colour::text);
            drawText (g, step.undos > 0 ? "Undo" : "Redo", TextStyle::body, button, juce::Justification::centred);
        }

        if (i != opened) continue;

        auto lines = juce::Rectangle<int> (detailInset, area.getBottom(), getWidth() - detailInset - size::inset, 0);
        const auto nextLine = [&] { lines = lines.withTrimmedTop (lines.getHeight()).withHeight (smallLineHeight); return lines; };
        g.setColour (colour::text2);
        for (auto& line : details) drawText (g, line, TextStyle::small, nextLine());
        if (script.isEmpty()) continue;

        const auto box = juce::Rectangle<int> (detailInset - 8, lines.getBottom() + 6, getWidth() - detailInset + 8 - size::inset, script.size() * smallLineHeight + 8);
        drawSunk (g, box.toFloat(), size::radiusControl);
        g.setColour (colour::text2);
        lines = juce::Rectangle<int> (detailInset, box.getY() + 4, box.getWidth() - 16, 0);
        for (auto& line : script) drawText (g, line, TextStyle::small, nextLine());
    }
}

void HistoryList::setHovered (int row, bool isOver)
{
    if (hovered == row && isOverButton == isOver) return;
    hovered = row;
    isOverButton = isOver;
    juce::String text;

    if (isOver)
    {
        const auto& step = steps[(std::size_t) row];
        if (step.undos > 1) text = "Also takes back the " + stepsText (step.undos - 1) + " made after it";
        if (step.redos > 1) text = "Also brings back the " + stepsText (step.redos - 1) + " made before it";
    }

    setTooltip (text);
    repaint();
}

void HistoryList::setOpen (int number)
{
    open = number;
    update (getWidth());
}

void HistoryList::mouseMove (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    const bool isOver = row >= 0 && steps[(std::size_t) row].undos + steps[(std::size_t) row].redos > 0 && buttonArea (row).contains (e.getPosition());
    setHovered (row, isOver);
}

void HistoryList::mouseExit (const juce::MouseEvent&)       { setHovered (-1, false); }

void HistoryList::mouseUp (const juce::MouseEvent& e)
{
    mouseMove (e);
    if (hovered < 0 || ! e.mouseWasClicked()) return;
    const auto step = steps[(std::size_t) hovered];
    if (isOverButton) review.undoOrRedo (step);
    else if (e.y < top (hovered) + rowHeight) setOpen (open == step.number ? 0 : step.number);
}
}
