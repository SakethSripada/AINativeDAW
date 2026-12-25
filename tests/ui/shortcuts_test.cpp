#include "UiFixture.h"
#include "ui/shell/ShortcutsPanel.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::ui;

namespace
{
std::vector<Action> found (const juce::String& words)
{
    std::vector<Action> actions;
    for (auto& area : ShortcutsPanel::find (words)) for (auto* a : area.actions) actions.push_back (a->action);
    return actions;
}

bool finds (const juce::String& words, Action a)        { return std::ranges::count (found (words), a) == 1; }
}

TEST_CASE ("the list of shortcuts has every action that has a key, once and in one area", "[ui][shortcuts]")
{
    const auto all = found ({});
    for (auto& a : allActions()) { INFO (a.name); CHECK (std::ranges::count (all, a.action) == (a.keys.empty() ? 0 : 1)); }

    juce::StringArray areas;
    for (auto& area : ShortcutsPanel::find ({})) areas.add (area.name);
    CHECK (areas == juce::StringArray { "File", "Edit", "Track", "Pattern", "Play", "View", "Help", "Tools", "Clips and notes", "Proposals" });
    CHECK (finds ({}, Action::showShortcuts));
}

TEST_CASE ("shortcuts are found by name, area and key", "[ui][shortcuts]")
{
    CHECK (found ("undo") == std::vector { Action::undo });
    CHECK (finds ("tools dr", Action::drawTool));
    CHECK (finds ("shift", Action::redo));
    CHECK_FALSE (finds ("shift", Action::undo));
    CHECK (finds ("+", Action::zoomIn));
    CHECK (found ("xylophone").empty());

   #if JUCE_MAC
    CHECK (found ("cmd+shift+u") == std::vector { Action::makeUnique });
    CHECK (shortcutText (Action::makeUnique) == "Shift Cmd U");
    CHECK (shortcutText (Action::motionPace) == "Option Cmd M");
   #else
    CHECK (found ("ctrl+shift+u") == std::vector { Action::makeUnique });
    CHECK (shortcutText (Action::makeUnique) == "Ctrl Shift U");
   #endif
    CHECK (shortcutText (Action::play) == "Space");
    CHECK (shortcutText (Action::octaveUp) == "Shift Up");
}

TEST_CASE_METHOD (daw::test::UiFixture, "what only the application can do reaches it from every menu", "[ui][shortcuts]")
{
    std::vector<Action> asked;
    MainView::Host host;
    host.perform = [&] (Action a) { asked.push_back (a); };
    view.reset();
    view = std::make_unique<MainView> (session, transport, std::move (host));

    for (auto a : { Action::showShortcuts, Action::openDemo, Action::soundCredits, Action::about }) view->perform (a);
    CHECK (asked == std::vector { Action::showShortcuts, Action::openDemo, Action::soundCredits, Action::about });
}

TEST_CASE_METHOD (daw::test::UiFixture, "the logo is in the corner, and on a Mac the menus are not in the window", "[ui][shortcuts]")
{
    const auto rowsOf = [&] (const char* name)
    {
        juce::StringArray rows;
        const auto menu = view->menuModel().getMenuForIndex (view->menuModel().getMenuBarNames().indexOf (name), name);
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) rows.add (i.getItem().text);
        return rows;
    };

    const auto* logo = find<LogoButton> (*view);
    REQUIRE (logo != nullptr);
    CHECK (find<juce::MenuBarComponent> (*view) != nullptr);
    CHECK (logo->getRight() <= find<juce::MenuBarComponent> (*view)->getX());
    CHECK (rowsOf ("File").contains ("Quit"));
    CHECK (rowsOf ("Help").contains ("About SpritzDAW"));

    MainView::Host host;
    host.hasSystemMenuBar = true;
    view.reset();
    view = std::make_unique<MainView> (session, transport, std::move (host));
    logo = find<LogoButton> (*view);
    REQUIRE (logo != nullptr);
    CHECK (find<juce::MenuBarComponent> (*view) == nullptr);
    CHECK (logo->getRight() <= find<TransportBar> (*view)->getX());
    CHECK (logo->getY() < size::transport);

    // These have their place in the menu with the program's name.
    CHECK_FALSE (rowsOf ("File").contains ("Quit"));
    CHECK_FALSE (rowsOf ("File").contains ("Settings..."));
    CHECK_FALSE (rowsOf ("Help").contains ("About SpritzDAW"));
    CHECK (rowsOf ("File").contains ("Save"));
    CHECK (view->applicationMenu().getNumItems() == 2);
}
