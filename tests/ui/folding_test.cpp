#include "Docking.h"
#include "ui/controls/ToolRow.h"

using namespace daw;
using namespace daw::ui;
using test::Docking, test::item;

TEST_CASE_METHOD (Docking, "a group folds to its tabs, and a tab or a key opens it again", "[ui][docking]")
{
    views().fold (View::steps);
    auto& g = group (View::steps);
    CHECK (g.getHeight() == layout::tabRow);
    CHECK_FALSE (views().pane (View::steps)->isVisible());
    CHECK (view->focused() == View::song);

    click (g.tabs(), g.tabs().placeOf (1).getCentre());
    CHECK (views().isInFront (View::notes));
    CHECK (view->focused() == View::notes);

    // At a side it is a strip of icons.
    views().open (View::history);
    views().fold (View::history);
    CHECK (group (View::history).getWidth() == layout::tabRow);
    CHECK (group (View::history).getHeight() == host().getHeight());
    view->perform (Action::showHistory);
    CHECK (views().isInFront (View::history));
}

TEST_CASE_METHOD (Docking, "groups folded side by side give their room to the song, and every tab can be clicked", "[ui][docking]")
{
    views().move (View::mixer, { layout::Place::Kind::beside, View::steps, layout::Side::right }, false);
    views().fold (View::steps);
    views().fold (View::mixer);
    CHECK (group (View::song).getHeight() == host().getHeight() - layout::gutter - layout::tabRow);

    auto& edge = *host().edges().front();
    drag (edge, { 100, 2 }, { 100, 900 });
    for (auto v : { View::steps, View::mixer })
    {
        auto& tabs = group (v).tabs();
        CHECK (host().getLocalBounds().contains (group (v).getBounds()));
        CHECK (tabs.getLocalBounds().contains (tabs.placeOf (tabOf (v))));
    }
    click (group (View::mixer).tabs(), group (View::mixer).tabs().placeOf (0).getCentre());
    CHECK (views().isInFront (View::mixer));
}

TEST_CASE_METHOD (Docking, "something always stays open, so there is a next view", "[ui][docking]")
{
    views().close (View::song);
    views().open (View::history);
    views().fold (View::steps);
    auto* fold = buttonOf (View::history);
    REQUIRE (fold != nullptr);
    CHECK_FALSE (fold->isEnabled());
    CHECK_FALSE (item (layoutmenu::forView (views(), View::history), "Fold").isEnabled);
    views().fold (View::history);
    view->perform (Action::nextView);
    CHECK (view->focused() == View::history);
}

TEST_CASE_METHOD (Docking, "a view that folded for want of room opens by its button and its menu, and only for as long", "[ui][docking]")
{
    views().move (View::mixer, { layout::Place::Kind::edge, {}, layout::Side::bottom }, false);
    const auto tree = views().layout().main;
    const auto large = group (View::steps).getBounds();
    view->setSize (1100, 700);
    REQUIRE_FALSE (views().isInFront (View::mixer));

    SECTION ("its button")
    {
        auto* show = buttonOf (View::mixer);
        REQUIRE (show != nullptr);
        CHECK (show->getTooltip() == "Show the view");
        show->onClick();
        CHECK (view->focused() == View::mixer);
    }
    SECTION ("its menu")    { item (layoutmenu::forView (views(), View::mixer), "Unfold").action(); }

    CHECK (views().isInFront (View::mixer));
    CHECK_FALSE (views().isInFront (View::steps));
    CHECK (views().layout().main == tree);
    view->setSize (1440, 900);
    CHECK (views().isInFront (View::mixer));
    CHECK (group (View::steps).getBounds() == large);
}

TEST_CASE_METHOD (Docking, "choosing a tab, folding or maximizing in a small window leaves the sizes for a large one alone", "[ui][docking]")
{
    views().choose ("Writing");
    const int height = group (View::notes).getHeight();
    view->setSize (1100, 700);
    REQUIRE (group (View::notes).getHeight() < height);
    views().open (View::steps);
    views().maximize (View::steps, true);
    views().maximize (View::steps, false);
    views().fold (View::steps);
    views().open (View::notes);
    view->setSize (1440, 900);
    CHECK (group (View::notes).getHeight() == height);
}

TEST_CASE_METHOD (Docking, "only sheets that change are painted again", "[ui][docking]")
{
    /** Counts what a component asks to have painted. */
    struct Watch final : juce::CachedComponentImage
    {
        explicit Watch (int& c) : count (c) {}
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override                               { ++count; return true; }
        bool invalidate (const juce::Rectangle<int>&) override      { ++count; return true; }
        void releaseResources() override {}
        int& count;
    };

    views().move (View::mixer, { layout::Place::Kind::beside, View::steps, layout::Side::right }, false);
    views().open (View::history);
    int song = 0, history = 0, mixer = 0;
    group (View::song).setCachedComponentImage (new Watch (song));
    group (View::history).setCachedComponentImage (new Watch (history));
    group (View::mixer).setCachedComponentImage (new Watch (mixer));

    const auto edges = host().edges();
    const auto between = std::find_if (edges.begin(), edges.end(), [&] (auto* e) { return e->getX() == group (View::steps).getRight(); });
    REQUIRE (between != edges.end());
    frame();
    song = history = mixer = 0;
    drag (**between, { 2, 100 }, { -60, 100 });
    CHECK (mixer > 0);
    CHECK (song == 0);
    CHECK (history == 0);

    mixer = 0;
    views().open (View::sound);
    CHECK (song + history + mixer == 0);
    for (auto v : { View::song, View::history, View::mixer }) group (v).setCachedComponentImage (nullptr);
}

TEST_CASE_METHOD (Docking, "before anyone changed it, the layout follows the size of the window", "[ui][docking]")
{
    CHECK_FALSE (layouts.current());
    view->setSize (1920, 1080);
    CHECK (group (View::steps).getHeight() == 520);
    view->setSize (1100, 700);
    CHECK (group (View::steps).getHeight() == 356);
    views().keep();
    view->setSize (1920, 1080);
    CHECK (group (View::steps).getHeight() == 356);
}

TEST_CASE_METHOD (Docking, "in a small window others fold for what was asked for", "[ui][docking]")
{
    view->setSize (1100, 700);
    for (auto v : { View::steps, View::notes, View::sound }) views().move (v, { layout::Place::Kind::edge, {}, layout::Side::left, -1, 480 }, false);
    for (int i = 1; i < numViews; ++i)
    {
        if (! views().has ((View) i)) continue;
        views().open ((View) i);
        INFO (layout::infoOf ((View) i).title);
        CHECK (views().isInFront ((View) i));
        CHECK (views().isInFront (View::song));
    }
}

TEST_CASE_METHOD (Docking, "every view draws at its smallest size", "[ui][docking]")
{
    for (int i = 0; i < numViews; ++i)
    {
        auto* pane = views().pane ((View) i);
        if (pane == nullptr) continue;
        const auto& info = layout::infoOf ((View) i);
        INFO (info.title);
        pane->setBounds (0, 0, info.smallestWidth, info.smallestHeight);
        const auto picture = pane->createComponentSnapshot (pane->getLocalBounds());
        CHECK (picture.getPixelAt (info.smallestWidth - 2, info.smallestHeight - 2).isOpaque());
    }
}

TEST_CASE_METHOD (Docking, "every tool of a view can be reached at its smallest size", "[ui][docking]")
{
    views().open (View::notes);
    for (auto v : { View::song, View::steps, View::notes })
    {
        INFO (layout::infoOf (v).title);
        auto* pane = views().pane (v);
        auto* tools = find<ToolRow> (*pane);
        REQUIRE (tools != nullptr);
        const auto namesIn = [] (const juce::PopupMenu& menu) { int n = 0; for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) n += ! i.getItem().isSeparator; return n; };

        for (int width : { 2000, 860, 640, layout::infoOf (v).smallestWidth })
        {
            INFO (width);
            pane->setSize (width, layout::infoOf (v).smallestHeight);
            int hidden = 0;
            for (auto* tool : tools->getChildren())
            {
                if (tool->isVisible()) CHECK (tools->getLocalBounds().contains (tool->getBounds()));
                else if (tool != &tools->moreButton()) { CHECK (tools->isInMenu (*tool)); ++hidden; }
            }
            CHECK (tools->moreButton().isVisible() == (hidden > 0));
            CHECK (namesIn (tools->menu()) >= hidden);
        }
    }

    // The piano roll at a side of the window.
    views().move (View::notes, { layout::Place::Kind::edge, {}, layout::Side::left, -1, 480 }, false);
    auto* tools = find<ToolRow> (*views().pane (View::notes));
    CHECK (tools->moreButton().isVisible());
    CHECK (item (tools->menu(), "Quantize").action != nullptr);
}

TEST_CASE_METHOD (Docking, "a proposal opens nothing that folded for want of room", "[ui][docking][review]")
{
    views().open (View::proposals);
    views().open (View::history);
    views().move (View::notes, { layout::Place::Kind::edge, {}, layout::Side::left, -1, 480 }, false);
    view->setSize (1100, 700);
    REQUIRE_FALSE (views().isInFront (View::history));
    REQUIRE (proposals.create ("t1.vol = -3dB", "Quieter", "agent"));
    CHECK_FALSE (views().isInFront (View::proposals));
    CHECK (views().isInFront (View::notes));
}
