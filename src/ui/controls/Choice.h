#pragma once

#include "ui/controls/Button.h"
#include "ui/support/WheelTurn.h"

namespace daw::ui
{
/** Two to four exclusive options side by side. */
class Segmented final : public juce::Component, public HintSource, public juce::SettableTooltipClient, public ToolItem
{
public:
    struct Option { Icon icon = Icon::none; juce::String label, name, shortcut; };

    Segmented (juce::String name, std::vector<Option>);

    std::function<void (int)> onChange;
    int getSelected() const                 { return selected; }
    void setSelected (int);                 // reports nothing
    int idealWidth() const override;
    void addTo (juce::PopupMenu&) override;

    /** For one that chooses a page, so that it doesn't outweigh what is on the page. */
    void setQuiet (bool q)                  { isQuiet = q; repaint(); }
    /** Why none of them can be chosen, shown in its tooltip and in the hint bar while it is disabled. */
    void setReasonWhenDisabled (juce::String r)     { reason = std::move (r); }

    /** For one that chooses the character of a device. The face of the chosen option, with ink on it. */
    void setChosenFace (const Shade& s)     { chosenFace = s; repaint(); }
    /** Shares the whole width among the options, each with as much more as the others. */
    void setFillsWidth (bool f)             { fillsWidth = f; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    void enablementChanged() override                       { repaint(); }
    juce::String getTooltip() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Option> options;
    juce::String reason;
    int selected = 0, hovered = -1;
    bool isQuiet = false, fillsWidth = false;
    Shade chosenFace = shade::onFace;

    int widthOf (const Option&) const;
    int optionAt (int x) const;
    void choose (int);
};

/** Shows a value and opens a menu of others with it under the pointer. Opening is on mouse
    down, so press, drag and release makes one gesture. The wheel steps without opening. */
class Dropdown final : public juce::Component, public HintSource, public juce::SettableTooltipClient, public ToolItem
{
public:
    /** `depth` moves it in below the one it belongs to, in the menu only. */
    struct Item { int id = 0; juce::String text; juce::Colour swatch {}; bool startsGroup = false; int depth = 0; bool operator== (const Item&) const = default; };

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
    void setFlat (bool f)                   { if (std::exchange (isFlat, f) != f) repaint(); }          // it lies in a body with others, and has none of its own
    void setStrong (bool s)                 { if (std::exchange (isStrong, s) != s) repaint(); }
    void setIcon (Icon i)                   { icon = i; repaint(); }            // before the value, instead of a name
    /** Why there is nothing to choose, shown in its tooltip and in the hint bar while it is disabled. */
    void setReasonWhenDisabled (juce::String r)     { reason = std::move (r); }
    int idealWidth() const override;        // of the longest item
    void addTo (juce::PopupMenu&) override;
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
    juce::String getTooltip() override;

private:
    std::vector<Item> items;
    juce::String textWhenNone, reason;
    Icon icon = Icon::none;
    int selected = 0;
    bool isOpen = false, isStrong = false, isFlat = false;
    WheelSteps wheel;

    const Item* current() const;
    TextStyle style() const                 { return isStrong ? TextStyle::strong : TextStyle::body; }
    int widthAround() const                 { return 8 + (icon != Icon::none ? 20 : 0) + 4 + 12 + 4; }
    int spaceForText() const                { return getWidth() - widthAround(); }
    juce::PopupMenu menu();
    void open();
    void choose (int id);
};
}
