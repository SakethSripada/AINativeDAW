#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** Tabs with an icon, a word and a shortcut. The selected one has the surface of the toolbar
    below and nothing between them; a mark under its icon says that the pane has the keyboard. */
class TabBar final : public juce::Component, public HintSource
{
public:
    struct Tab { Icon icon; juce::String label, shortcut; };

    explicit TabBar (std::vector<Tab>);

    std::function<void (int)> onChange;
    std::function<void (int)> onDoubleClick;
    void setSelected (int);                 // reports nothing; -1 for none
    void setLabel (int, juce::String);
    int getSelected() const                 { return selected; }
    const Tab& getTab (int i) const         { return tabs[(std::size_t) i]; }
    void setPaneHasFocus (bool);
    int idealWidth() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Tab> tabs;
    int selected = 0, hovered = -1;
    bool hasFocus = false;

    int widthOf (const Tab&) const;
    int tabAt (int x) const;
};
}
