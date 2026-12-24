#pragma once

#include "ui/controls/SearchField.h"
#include "ui/support/Actions.h"

namespace daw::ui
{
/** Every shortcut by area, read from the list of actions, with a line to search them by name, area or key. */
class ShortcutsPanel final : public juce::Component, private juce::KeyListener
{
public:
    static constexpr int idealWidth = 820, idealHeight = 640;

    ShortcutsPanel();

    struct Area { juce::String name; std::vector<const ActionInfo*> actions; };

    /** The actions with a shortcut for which every word begins a word of their name, area or keys. */
    static std::vector<Area> find (const juce::String& words);

    void searchFor (const juce::String& words)          { search.setText (words, juce::sendNotificationSync); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void focusGained (FocusChangeType) override         { search.grabKeyboardFocus(); }

private:
    /** Two columns, filled one after the other. */
    struct List final : juce::Component
    {
        std::vector<Area> areas;

        int columnBreak() const;                        // the first area of the second column
        int idealHeight() const;
        void paint (juce::Graphics&) override;
    };

    SearchField search { "Search shortcuts", "Search, for example Loop or Shift" };
    List list;
    juce::Viewport view;

    void update();
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
};
}
