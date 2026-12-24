#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using daw::test::UiFixture;

TEST_CASE_METHOD (UiFixture, "templates are in the File menu, right after New", "[ui][menus]")
{
    ui::MainView::Host host;
    host.proposals = &proposals;
    juce::String chosen;
    host.templates = [] { return std::array { juce::StringArray { "Trap", "House" }, juce::StringArray { "Mine" } }; };
    host.newFromTemplate = [&] (const juce::String& name) { chosen = name; };
    view.reset();
    view = std::make_unique<ui::MainView> (session, transport, std::move (host));

    auto menu = view->menuModel().getMenuForIndex (0, "File");
    juce::PopupMenu::MenuItemIterator rows (menu);
    REQUIRE (rows.next());
    CHECK (rows.getItem().text == "New");
    REQUIRE (rows.next());
    CHECK (rows.getItem().text == "New from Template");
    REQUIRE (rows.getItem().subMenu != nullptr);

    juce::StringArray names;
    for (juce::PopupMenu::MenuItemIterator inside (*rows.getItem().subMenu); inside.next();)
        if (! inside.getItem().isSeparator)
        {
            names.add (inside.getItem().text);
            if (inside.getItem().text == "House") inside.getItem().action();
        }

    CHECK (names == juce::StringArray { "Trap", "House", "Mine" });
    CHECK (chosen == "House");
}
