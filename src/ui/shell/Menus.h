#pragma once

#include "ui/support/Actions.h"
#include <array>

namespace daw::ui
{
/** The menu bar, built from the list of actions. */
class Menus final : public juce::MenuBarModel
{
public:
    explicit Menus (juce::ApplicationCommandManager& m) : manager (m)       { setApplicationCommandManagerToWatch (&manager); }

    /** What "New from template" offers, asked for each time: the ones that come with the application, then the
        user's own. Without it the row isn't there. */
    std::function<std::array<juce::StringArray, 2>()> templates;
    std::function<void (const juce::String& name)> onTemplate;

    /** What "Open recent" opens, made each time. Without it the row isn't there. */
    std::function<juce::PopupMenu()> recentSongs;

    /** The whole menu of plugins, made each time. Without it there is none. */
    std::function<juce::PopupMenu()> plugins;
    static constexpr const char* pluginsName = "Plugins";

    /** On a Mac the menus are at the top of the screen, and what belongs to the program is in the menu with its name. */
    void setInSystemBar()
    {
        isInSystemBar = true;
        setApplicationCommandManagerToWatch (nullptr);  // each is made when it opens, so there is no need to make all of them after every action
    }

    /** An action as a row, with its state and shortcut. Nothing if it can't be performed at all. */
    std::optional<juce::PopupMenu::Item> itemFor (Action a) const
    {
        juce::ApplicationCommandInfo info ((int) a);
        if (manager.getTargetForCommand ((int) a, info) == nullptr) return {};

        // addCommandItem would do, except that it spells shortcuts its own way.
        juce::PopupMenu::Item item (findAction (a)->name);
        item.itemID = (int) a;
        item.commandManager = &manager;
        item.isEnabled = (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
        item.isTicked = (info.flags & juce::ApplicationCommandInfo::isTicked) != 0;
        item.shortcutKeyDescription = shortcutText (a);
        return item;
    }

    /** These actions as one menu, with a line where there is Action::none. */
    juce::PopupMenu menuOf (std::initializer_list<Action> actions) const
    {
        juce::PopupMenu menu;
        for (auto a : actions)
            if (a == Action::none)            menu.addSeparator();
            else if (auto item = itemFor (a)) menu.addItem (std::move (*item));
        return menu;
    }

    juce::StringArray getMenuBarNames() override
    {
        juce::StringArray names;
        for (auto& a : allActions()) if (*a.menu != 0) names.addIfNotAlreadyThere (a.menu);
        if (plugins != nullptr) names.insert (names.indexOf ("View"), pluginsName);
        return names;
    }

    juce::PopupMenu getMenuForIndex (int, const juce::String& name) override
    {
        if (name == pluginsName) return plugins();
        juce::PopupMenu menu;

        for (auto& a : allActions())
            if (name == a.menu && ! (isInSystemBar && isInApplicationMenu (a.action)))
            {
                if (a.startsGroup) menu.addSeparator();
                if (auto item = itemFor (a.action)) menu.addItem (std::move (*item));
                else continue;
                if (a.action == Action::newProject && templates != nullptr) menu.addSubMenu ("New from template", templateMenu());
                if (a.action == Action::openProject && recentSongs != nullptr) menu.addSubMenu ("Open recent", recentSongs());
            }

        if (onMenu) onMenu (menu, name);
        return menu;
    }

    /** Adds what isn't in the list of actions to a menu that is about to open. */
    std::function<void (juce::PopupMenu&, const juce::String& name)> onMenu;

    void menuItemSelected (int, int) override {}

private:
    juce::ApplicationCommandManager& manager;
    bool isInSystemBar = false;

    static bool isInApplicationMenu (Action a)          { return a == Action::settings || a == Action::quit || a == Action::about; }

    juce::PopupMenu templateMenu() const
    {
        juce::PopupMenu menu;
        for (auto& names : templates())
        {
            if (menu.getNumItems() > 0 && ! names.isEmpty()) menu.addSeparator();
            for (auto& name : names) menu.addItem (name, [run = onTemplate, name] { run (name); });
        }
        return menu;
    }
};
}
