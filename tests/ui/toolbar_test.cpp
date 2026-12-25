#include "UiFixture.h"
#include "ui/controls/Choice.h"
#include "ui/controls/TabStrip.h"
#include "ui/controls/ToolRow.h"
#include "ui/notes/NotesView.h"
#include "ui/controls/PatternBar.h"
#include "ui/controls/SwingButton.h"
#include "ui/steps/StepsView.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

namespace
{
struct Tools
{
    LookAndFeel theme;
    Button first { "First", Icon::none, "First", Button::Face::solid }, second { "Second", Icon::none, "Second", Button::Face::solid }, last { "Last", Icon::none, "Last", Button::Face::solid };
    Dropdown choice { "Choice" };
    ToolRow row;

    Tools()
    {
        choice.setItems ({ { 1, "One" }, { 2, "Two" } });
        choice.setSelected (1);
        row.add (first,  { .group = 0, .importance = 4 });
        row.add (choice, { .group = 1, .importance = 2, .width = 80, .label = "Name" });
        row.add (second, { .group = 1, .importance = 1 });
        row.add (last,   { .group = 2, .importance = 3, .side = ToolRow::Side::right });
        row.setSize (600, size::toolbar);
    }

    std::vector<juce::String> menuNames()
    {
        const auto menu = row.menu();
        std::vector<juce::String> names;
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) if (! i.getItem().isSeparator) names.push_back (i.getItem().text);
        return names;
    }
};
}

TEST_CASE_METHOD (Tools, "a toolbar puts groups apart and the right side at its end", "[ui][toolbar]")
{
    CHECK (first.getX() == 0);
    CHECK (first.getHeight() == size::controlHeight);
    CHECK (second.getX() - choice.getRight() == size::gap);
    CHECK (choice.getX() - first.getRight() > size::groupGap);          // its label is before it
    CHECK (last.getRight() == 600);
    CHECK (row.freeArea().getX() == second.getRight() + size::groupGap);
    CHECK (row.freeArea().getRight() == last.getX() - size::groupGap);
    CHECK_FALSE (row.moreButton().isVisible());
}

TEST_CASE_METHOD (Tools, "what has no room in a toolbar is in its More menu, the least important first", "[ui][toolbar]")
{
    std::vector<juce::Component*> gone;
    std::vector<juce::String> order;

    for (int width = 600; width >= 24; --width)
    {
        row.setSize (width, size::toolbar);
        for (auto* c : std::initializer_list<juce::Component*> { &first, &choice, &second, &last })
        {
            REQUIRE (c->isVisible() != row.isInMenu (*c));
            if (c->isVisible()) REQUIRE (row.getLocalBounds().contains (c->getBounds()));
            if (row.isInMenu (*c) && std::find (gone.begin(), gone.end(), c) == gone.end()) { gone.push_back (c); order.push_back (c->getName()); }
        }
        REQUIRE (row.moreButton().isVisible() == ! gone.empty());
        if (! gone.empty()) REQUIRE (row.moreButton().getRight() == width);
    }

    CHECK (order == std::vector<juce::String> { "Second", "Choice", "Last", "First" });
    CHECK (menuNames() == std::vector<juce::String> { "First", "Choice, One", "Second", "Last" });       // but listed in their usual order

    row.setSize (600, size::toolbar);
    CHECK_FALSE (row.moreButton().isVisible());
    CHECK (first.isVisible());
}

TEST_CASE_METHOD (Tools, "tools do the same from the More menu as in their place", "[ui][toolbar]")
{
    row.setSize (24, size::toolbar);
    int chosen = 0;
    choice.onChange = [&] (int id) { chosen = id; };
    second.setEnabled (false);
    const auto menu = row.menu();

    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
    {
        auto& item = i.getItem();
        if (item.text == "Second") CHECK_FALSE (item.isEnabled);
        if (item.text != "Choice, One") continue;
        REQUIRE (item.subMenu != nullptr);
        for (juce::PopupMenu::MenuItemIterator sub (*item.subMenu); sub.next();)
        {
            CHECK (sub.getItem().isTicked == (sub.getItem().text == "One"));
            if (sub.getItem().text == "Two") sub.getItem().action();
        }
    }

    CHECK (chosen == 2);
    CHECK (choice.getSelected() == 2);
}

TEST_CASE ("tabs give up their shortcuts first, then the last ones go into a menu, but never the selected one", "[ui][toolbar]")
{
    LookAndFeel theme;
    TabStrip tabs { { { Icon::steps, "Steps", "F6" }, { Icon::notes, "Notes", "F7" }, { Icon::mixer, "Mixer", "F9" }, { Icon::devices, "Devices", "F8" } } };
    int shown = -1;
    tabs.onChange = [&] (int i) { shown = i; tabs.setSelected (i); };
    tabs.setSize (tabs.idealWidth(), 32);
    const int full = tabs.placeOf (3).getRight();
    CHECK (full == tabs.idealWidth());

    tabs.setSize (full - 1, 32);
    CHECK (tabs.placeOf (3).getRight() < full - 20);
    CHECK_FALSE (tabs.moreButton().isVisible());

    tabs.setSelected (3);
    for (int width = full; width >= 130; --width)
    {
        tabs.setSize (width, 32);
        REQUIRE_FALSE (tabs.isInMenu (3));
        REQUIRE (tabs.placeOf (3).getRight() <= width);
        REQUIRE (tabs.moreButton().isVisible() == (tabs.isInMenu (0) || tabs.isInMenu (1) || tabs.isInMenu (2)));
        if (tabs.moreButton().isVisible()) REQUIRE (tabs.moreButton().getRight() <= width);
        if (! tabs.isInMenu (2)) REQUIRE_FALSE (tabs.isInMenu (1));
    }

    REQUIRE (tabs.isInMenu (2));
    const auto menu = tabs.menu();
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) if (i.getItem().text == "Mixer") i.getItem().action();
    CHECK (shown == 2);
    CHECK_FALSE (tabs.isInMenu (2));            // so that it can be seen to be the one that is shown

    test::UiFixture::click (tabs, tabs.placeOf (2).getCentre());
    CHECK (shown == 2);
}

TEST_CASE ("a disabled choice says why", "[ui][toolbar]")
{
    LookAndFeel theme;
    Dropdown lane { "Track" };
    lane.setTooltip ("Which track to write for");
    lane.setReasonWhenDisabled ("Only one track plays this pattern");
    CHECK (lane.getTooltip() == "Which track to write for");
    lane.setEnabled (false);
    CHECK (lane.getTooltip().contains ("Only one track"));
    CHECK (lane.hintAt ({}, {}).subject.contains ("Only one track"));

    Button ghosts { "Ghosts", Icon::notes };
    ghosts.setReasonWhenDisabled ("Only one track plays this pattern");
    ghosts.setEnabled (false);
    CHECK (ghosts.getTooltip().contains ("Only one track"));
}

TEST_CASE ("rows and steps grow with the room there is", "[ui][toolbar][steps]")
{
    std::string song = "g = track.group('Beat'); ";
    for (int i = 0; i < 6; ++i) song += "a" + std::to_string (i) + " = track.add('Hit " + std::to_string (i) + "', in=g); ";
    song += "clip.add(g, at=1, len=1bar, notes='Hit 0: 1\nHit 1: 1\nHit 2: 1\nHit 3: 1\nHit 4: 1\nHit 5: 1')";
    test::UiFixture ui { song };
    INFO (ui.problem);
    REQUIRE (ui.problem.empty());
    ui.view->setSize (1440, 900);
    ui.view->views().open (View::steps);
    auto* steps = dynamic_cast<StepsView*> (ui.view->views().pane (View::steps));
    REQUIRE (steps != nullptr);

    const auto rowHeightAt = [&] (int height) { steps->setSize (1200, height); return steps->rows().rowHeight(); };
    CHECK (rowHeightAt (900) == StepLayout::highRow);
    CHECK (rowHeightAt (260) == StepLayout::lowRow);

    // In between, the rows fill what is above the velocities.
    const int between = rowHeightAt (460);
    CHECK (between > StepLayout::usualRow);
    CHECK (between < StepLayout::highRow);
    CHECK (steps->rows().getHeight() - steps->rows().idealHeight() < 7);

    StepLayout bar;
    bar.length = bar.bar;
    bar.fitTo (1200);
    CHECK (bar.totalWidth() <= 1200);
    CHECK (bar.totalWidth() > 1200 - bar.count());
}

TEST_CASE ("the tools of an editor stay on show, and each that can do nothing says why", "[ui][toolbar]")
{
    test::UiFixture ui { "a = track.add('Lead')\nb = track.add('Empty')\np = pattern.add(a, len=1bar)\nsong.key = ''" };
    INFO (ui.problem);
    REQUIRE (ui.problem.empty());
    ui.view->setSize (1900, 900);
    auto& selection = ui.view->state().selection;

    const auto check = [&] (ToolRow& row)
    {
        CHECK (row.isVisible());
        const std::function<void (juce::Component&)> visit = [&] (juce::Component& parent)
        {
            for (auto* c : parent.getChildren())
            {
                INFO (c->getTitle());
                if (c == &row.moreButton()) continue;
                CHECK (c->isVisible());
                auto* hint = dynamic_cast<HintSource*> (c);
                if (! c->isEnabled())
                {
                    REQUIRE (hint != nullptr);
                    CHECK (hint->hintAt ({ 2, 2 }, {}).subject.contains (": "));
                    CHECK (dynamic_cast<juce::TooltipClient&> (*c).getTooltip().contains ("\n"));
                }
                visit (*c);
            }
        };
        visit (row);
    };

    for (const auto editor : { View::steps, View::notes })
    {
        INFO ((editor == View::steps ? "steps" : "notes"));
        ui.view->views().open (editor);
        auto& pane = *ui.view->views().pane (editor);
        auto* row = test::UiFixture::find<ToolRow> (pane);
        auto* bar = test::UiFixture::find<PatternBar> (pane);
        auto* swing = test::UiFixture::find<SwingButton> (pane);
        REQUIRE (row != nullptr);
        REQUIRE (bar != nullptr);
        REQUIRE (swing != nullptr);

        // A pattern without notes, then a track that nothing can be written for before it has a sound, from which the
        // other pattern can still be chosen.
        ui.view->state().selectTrack (1);
        REQUIRE (selection.pattern() == 1);
        check (*row);
        CHECK (swing->isEnabled());

        ui.view->state().selectTrack (2);
        REQUIRE (selection.pattern() == 0);
        check (*row);
        CHECK_FALSE (swing->isEnabled());
        auto* patterns = test::UiFixture::find<Dropdown> (*bar);
        REQUIRE (patterns != nullptr);
        CHECK (patterns->isEnabled());
        patterns->onChange (1);
        CHECK (selection.pattern() == 1);
        CHECK (swing->isEnabled());
    }

    // Nothing at all to work on.
    test::UiFixture empty;
    empty.view->setSize (1900, 900);
    for (const auto editor : { View::steps, View::notes })
    {
        empty.view->views().open (editor);
        auto& pane = *empty.view->views().pane (editor);
        check (*test::UiFixture::find<ToolRow> (pane));
        CHECK_FALSE (test::UiFixture::find<SwingButton> (pane)->isEnabled());
    }
}

TEST_CASE ("the swing button has room for its amount", "[ui][toolbar][steps]")
{
    test::UiFixture ui { "a = track.add('Lead')\np = pattern.add(a, len=1bar)" };
    REQUIRE (ui.problem.empty());
    ui.view->setSize (1440, 900);
    ui.view->state().selectTrack (1);
    ui.view->views().open (View::steps);
    auto* swing = test::UiFixture::find<SwingButton> (*ui.view->views().pane (View::steps));
    REQUIRE (swing != nullptr);
    REQUIRE (ui.session.run ("song.swing = 50", {}));
    CHECK (swing->getTitle().contains ("50"));
    CHECK (swing->getWidth() >= swing->idealWidth());
}
