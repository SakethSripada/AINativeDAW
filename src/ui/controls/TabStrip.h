#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** Tabs with an icon, a word and a shortcut. The selected one has the surface of the toolbar
    below and nothing between them; a mark under its icon says that the pane has the keyboard.

    Where they don't all fit, the shortcuts go first and then the last tabs, into a More menu. The
    selected one always stays. */
class TabStrip final : public juce::Component, public HintSource
{
public:
    struct Tab { Icon icon; juce::String label, shortcut; };

    explicit TabStrip (std::vector<Tab>);

    std::function<void (int)> onChange;
    std::function<void (int)> onDoubleClick;
    void setSelected (int);                 // reports nothing; -1 for none
    void setLabel (int, juce::String);
    int getSelected() const                 { return selected; }
    const Tab& getTab (int i) const         { return tabs[(std::size_t) i]; }
    void setPaneHasFocus (bool);
    int idealWidth() const;

    bool isInMenu (int i) const             { return places[(std::size_t) i].isEmpty(); }
    juce::Rectangle<int> placeOf (int i) const          { return places[(std::size_t) i]; }
    Button& moreButton()                    { return more; }
    juce::PopupMenu menu();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Tab> tabs;
    std::vector<juce::Rectangle<int>> places;       // empty for one that is in the menu
    Button more { "More tabs", Icon::more };
    int selected = 0, hovered = -1;
    bool hasFocus = false, showsShortcuts = true;

    static int widthOf (const Tab&, bool withShortcut);
    int tabAt (int x) const;
};
}
