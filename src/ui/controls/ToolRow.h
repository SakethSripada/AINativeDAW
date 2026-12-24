#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** A toolbar. Every tool has a place of its own that it keeps: one that has nothing to work on is dimmed by its
    view instead of hidden, so the others never move. What doesn't fit goes into a More menu at the right end, the
    least important first, so nothing is ever cut off or out of reach. */
class ToolRow final : public juce::Component
{
public:
    enum class Side { left, right };

    struct Place
    {
        int group = 0;                  // tools of one group stand closer together
        int importance = 0;             // the lowest goes into the menu first, and of equal ones the last
        Side side = Side::left;
        int width = 0;                  // if it isn't the one that the tool wants
        juce::String label {};          // before the tool
    };

    ToolRow();

    /** Tools stand in the order in which they are added; those of the right side from the right end inward. */
    template <class T>
    void add (T& tool, Place place)     { add (tool, tool, std::move (place)); }

    /** After a tool may have got another width. Moves and paints nothing if none has. */
    void refit();

    /** Between the tools of the left and those of the right side, for a name or a note. */
    juce::Rectangle<int> freeArea() const       { return middle; }

    bool isInMenu (const juce::Component&) const;
    Button& moreButton()                { return more; }
    juce::PopupMenu menu();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Item
    {
        juce::Component* component;
        ToolItem* tool;
        Place place;
        bool isInMenu = false;
        juce::Rectangle<int> labelArea {};
        int width = 0;                  // that it was placed with, or left out for
    };

    /** What paint() shows. */
    struct Label { juce::Rectangle<int> area; bool isVisible = false, isEnabled = false; bool operator== (const Label&) const = default; };

    std::vector<Item> items;
    std::vector<Label> labels;
    Button more { "More tools", Icon::more };
    juce::Rectangle<int> middle;

    void add (juce::Component&, ToolItem&, Place);
    static int widthOf (const Item&);
    int widthOfAll() const;
};
}
