#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** Tabs with an icon, a word and a shortcut. The selected one has the surface of the toolbar
    below and nothing between them; a mark under its icon says that the pane has the keyboard.

    Where they don't all fit, the shortcuts go first and then the last tabs, into a More menu. The
    selected one always stays.

    A strip that is told what its gestures do can also be the handle of what it stands for: tabs are dragged, and the
    empty part beside them stands for all of them together. */
class TabStrip final : public juce::Component, public HintSource
{
public:
    struct Tab { Icon icon; juce::String label, shortcut; };

    /** Above what is selected, or alone because that is folded away. At a side only the icons are left then, one below the
        other. A folded strip shows none as selected, and a tab is chosen when the button is let go, so that it can be
        dragged without opening. */
    enum class Form { row, foldedRow, foldedColumn };

    static constexpr int startOfDrag = 6;       // pixels, before a press is a drag

    explicit TabStrip (std::vector<Tab>);

    std::function<void (int)> onChange;
    std::function<void (int)> onDoubleClick;            // -1 for the empty part, here and below
    std::function<void (int)> onMenu;
    std::function<void (int, const juce::MouseEvent&)> onDrag;
    std::function<void()> onDrop;

    void setTabs (std::vector<Tab>, Form = Form::row);
    void setSelected (int);                 // reports nothing; -1 for none
    void setLabel (int, juce::String);
    int getSelected() const                 { return selected; }
    int size() const                        { return (int) tabs.size(); }
    const Tab& getTab (int i) const         { return tabs[(std::size_t) i]; }
    void setPaneHasFocus (bool);
    int idealWidth() const;

    bool isInMenu (int i) const             { return places[(std::size_t) i].isEmpty(); }
    juce::Rectangle<int> placeOf (int i) const          { return places[(std::size_t) i]; }
    juce::Rectangle<int> freeArea() const;

    /** Before which tab something would go that is let go at a distance from the left, and a mark that shows it. -1 for none. */
    int insertionAt (int x) const;
    void setInsertion (int);
    Button& moreButton()                    { return more; }
    juce::PopupMenu menu();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Tab> tabs;
    std::vector<juce::Rectangle<int>> places;       // empty for one that is in the menu
    Button more { "More tabs", Icon::more };
    Form form = Form::row;
    int selected = 0, hovered = -1, insertion = -1;
    std::optional<int> pressed;                     // nothing once other tabs have taken the place of what was pressed
    bool hasFocus = false, showsShortcuts = true, isDragging = false;

    static int widthOf (const Tab&, bool withShortcut);
    int tabAt (juce::Point<int>) const;
    int endOfTabs() const;
};
}
