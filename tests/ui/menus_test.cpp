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
    CHECK (rows.getItem().text == "New from template");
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

namespace
{
/** The row with this name, in the menu or in one inside it, which can be called the same. */
std::optional<juce::PopupMenu::Item> findRow (const juce::PopupMenu& menu, const juce::String& name, bool isMenu = false)
{
    for (juce::PopupMenu::MenuItemIterator rows (menu, true); rows.next();)
        if (rows.getItem().text == name && ! rows.getItem().isSectionHeader && (rows.getItem().subMenu != nullptr) == isMenu) return rows.getItem();
    return {};
}
}

TEST_CASE_METHOD (UiFixture, "the Plugins menu adds an instrument on a new track, then an effect to it, and lists both to open", "[ui][menus]")
{
    auto& model = view->menuModel();
    const auto menu = [&] { return model.getMenuForIndex (model.getMenuBarNames().indexOf ("Plugins"), "Plugins"); };
    REQUIRE (model.getMenuBarNames().contains ("Plugins"));
    CHECK_FALSE (findRow (menu(), "Open from this song", true)->isEnabled);

    const auto synth = findRow (menu(), "Synth");
    REQUIRE (synth);
    synth->action();
    const auto& scene = view->state().scene;
    REQUIRE (scene.trackList().size() == 1);
    const int track = scene.trackList().front().number;
    CHECK (view->state().selection.track() == track);
    REQUIRE (scene.devicesOn (track).size() == 1);
    CHECK (scene.devicesOn (track).front().isInstrument);

    const auto reverb = findRow (menu(), "Reverb");
    REQUIRE (reverb);
    reverb->action();
    CHECK (scene.devicesOn (track).size() == 2);
    CHECK (scene.trackList().size() == 1);

    const auto open = findRow (menu(), "Open from this song", true);
    REQUIRE (open->subMenu != nullptr);
    CHECK (findRow (*open->subMenu, "Reverb"));
}
