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
                juce::ApplicationCommandInfo info ((int) a.action);
                if (manager.getTargetForCommand ((int) a.action, info) == nullptr) continue;

                // addCommandItem would do, except that it spells shortcuts its own way.
                juce::PopupMenu::Item item (a.name);
                item.itemID = (int) a.action;
                item.commandManager = &manager;
                item.isEnabled = (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
                item.isTicked = (info.flags & juce::ApplicationCommandInfo::isTicked) != 0;
                item.shortcutKeyDescription = shortcutText (a.action);
                menu.addItem (std::move (item));
            }

        if (onMenu) onMenu (menu, name);
        return menu;
    }

    /** Adds what isn't in the list of actions to a menu that is about to open. */
    std::function<void (juce::PopupMenu&, const juce::String& name)> onMenu;

    void menuItemSelected (int, int) override {}

private:
    juce::ApplicationCommandManager& manager;
};
}
