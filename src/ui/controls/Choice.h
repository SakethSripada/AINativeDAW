#pragma once

#include "ui/controls/Button.h"
#include "ui/support/WheelTurn.h"

namespace daw::ui
{
/** Two to four exclusive options side by side. */
class Segmented final : public juce::Component, public HintSource, public juce::SettableTooltipClient
{
public:
    struct Option { Icon icon = Icon::none; juce::String label, name, shortcut; };

    Segmented (juce::String name, std::vector<Option>);

    std::function<void (int)> onChange;
    int getSelected() const                 { return selected; }
    void setSelected (int);                 // reports nothing
    int idealWidth() const;

    /** For one that chooses a page, so that it doesn't outweigh what is on the page. */
    void setQuiet (bool q)                  { isQuiet = q; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    void enablementChanged() override                       { repaint(); }
    juce::String getTooltip() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Option> options;
    int selected = 0, hovered = -1;
    bool isQuiet = false;

    int widthOf (const Option&) const;
    int optionAt (int x) const;
};

/** Shows a value and opens a menu of others with it under the pointer. Opening is on mouse
    down, so press, drag and release makes one gesture. The wheel steps without opening. */
class Dropdown final : public juce::Component, public HintSource
{
public:
    struct Item { int id = 0; juce::String text; juce::Colour swatch {}; bool startsGroup = false; bool operator== (const Item&) const = default; };

    explicit Dropdown (juce::String name);

    std::function<void (int id)> onChange;
    std::function<void (juce::PopupMenu&)> extendMenu;      // adds rows below; their actions are their own

    void setItems (std::vector<Item>);
    void setSelected (int id);              // reports nothing
    int getSelected() const                 { return selected; }

    /** What it shows of the selected item: long words are shortened before anything is cut off at the end,
        so that choices that differ only there can still be told apart. */
    juce::String shownText() const;
    bool showsAll() const;                  // false if some of the shown text is cut off
    void setStrong (bool s)                 { isStrong = s; repaint(); }
    void setTextWhenNone (juce::String t)   { if (std::exchange (textWhenNone, t) != t) repaint(); }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { repaint(); }
    void enablementChanged() override                       { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override             { repaint(); }
    void focusLost (FocusChangeType) override               { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Item> items;
    juce::String textWhenNone;
    int selected = 0;
    bool isOpen = false, isStrong = false;
    WheelSteps wheel;

    const Item* current() const;
    TextStyle style() const                 { return isStrong ? TextStyle::strong : TextStyle::body; }
    int spaceForText() const                { return getWidth() - 8 - 4 - 12 - 4; }
    void open();
    void choose (int id);
};
}
