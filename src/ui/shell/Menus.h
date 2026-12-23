#pragma once

#include "ui/support/Actions.h"

namespace daw::ui
{
/** The menu bar, built from the list of actions. */
class Menus final : public juce::MenuBarModel
{
public:
    explicit Menus (juce::ApplicationCommandManager& m) : manager (m)       { setApplicationCommandManagerToWatch (&manager); }

    juce::StringArray getMenuBarNames() override
    {
        juce::StringArray names;
        for (auto& a : allActions()) if (*a.menu != 0) names.addIfNotAlreadyThere (a.menu);
        return names;
    }

    juce::PopupMenu getMenuForIndex (int, const juce::String& name) override
    {
        juce::PopupMenu menu;

        for (auto& a : allActions())
            if (name == a.menu)
            {
                if (a.startsGroup) menu.addSeparator();
                menu.addCommandItem (&manager, (int) a.action);
            }

        return menu;
    }

    void menuItemSelected (int, int) override {}

private:
    juce::ApplicationCommandManager& manager;
};
}
