#pragma once

#include "ui/library/SoundRows.h"
#include "ui/support/Hint.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** The kinds of sounds, and what else can be added, at the left of the picker. */
class PlaceList final : public juce::Component, public HintSource
{
public:
    struct Entry
    {
        std::string id;
        juce::String name;
        Icon icon = Icon::none;
        juce::Colour color;
        int count = -1;                 // none is shown below 0
        bool startsGroup = false;
    };

    PlaceList()                         { setWantsKeyboardFocus (true); setTitle ("Kinds"); }

    std::function<void (const std::string&)> onChoose;
    std::function<void()> onLeave;      // Right or Enter: on to what the kind holds

    void setEntries (std::vector<Entry>);
    const std::vector<Entry>& entries() const   { return all; }
    void setChosen (const std::string& id);     // reports nothing
    const std::string& chosen() const           { return current; }
    void choose (const std::string& id)         { setChosen (id); if (onChoose) onChoose (std::string (id)); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (at (e.y)); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override             { repaint(); }
    void focusLost (FocusChangeType) override               { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    juce::Rectangle<int> areaOf (int index) const;

private:
    std::vector<Entry> all;
    std::string current;
    int hovered = -1;

    int at (int y) const;
    int rowHeight() const;
    void setHovered (int h)             { if (std::exchange (hovered, h) != h) repaint(); }
};
}
