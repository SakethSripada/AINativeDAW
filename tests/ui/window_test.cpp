#include "UiFixture.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

TEST_CASE ("the parts of the window lie apart, also in the smallest one", "[ui][window]")
{
    test::UiFixture window { "track.add('Kick')" };
    auto& view = *window.view;

    for (const auto [width, height] : { std::pair (1920, 1080), std::pair (1600, 1000), std::pair (1440, 900), std::pair (1300, 800), std::pair (1260, 760), std::pair (1100, 700) })
    {
        view.setSize (width, height);
        const auto areaOf = [&] (View v) { auto* g = view.layoutHost().groupOf (v); return view.getLocalArea (g->getParentComponent(), g->getBounds()); };
        CHECK (areaOf (View::song).getX() == size::gutter);
        CHECK (view.getWidth() - areaOf (View::song).getRight() == size::gutter);
        CHECK (areaOf (View::steps).getY() - areaOf (View::song).getBottom() == size::gutter);

        auto* bar = test::UiFixture::find<TransportBar> (view);
        REQUIRE (bar != nullptr);
        const auto& parts = bar->getChildren();

        for (int i = 0; i < parts.size(); ++i)
        {
            INFO (parts[i]->getTitle() << " at a width of " << width);
            if (! parts[i]->isVisible()) continue;
            CHECK (parts[i]->getWidth() >= 24);
            CHECK (bar->getLocalBounds().contains (parts[i]->getBounds()));
            for (int other = 0; other < i; ++other) if (parts[other]->isVisible()) CHECK_FALSE (parts[i]->getBounds().intersects (parts[other]->getBounds()));
        }
    }
}

TEST_CASE ("the round corners of the window's parts don't take the mouse", "[ui][window]")
{
    test::UiFixture window { "track.add('Kick')" };
    auto& view = *window.view;
    view.setSize (1600, 1000);
    view.setVisible (true);
    const auto song = view.getLocalArea (&view.song(), view.song().getLocalBounds());
    const auto picture = view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f);

    for (const auto corner : { song.getTopLeft(), song.getBottomRight().translated (-1, -1) })
    {
        CHECK (picture.getPixelAt (corner.x, corner.y).toString() == color::ground.toString());
        auto* hit = view.getComponentAt (corner);
        REQUIRE (hit != nullptr);
        CHECK ((hit == &view.song() || view.song().isParentOf (hit)));
    }
}

TEST_CASE ("a line parts two clips that overlap a little", "[ui][window]")
{
    // The first goes on for a hundredth of a beat, as audio of an uneven length does.
    test::UiFixture window { "t = track.add('Kick'); p = pattern.add(t, len=1bar, notes='C4@1:4')\nclip.place(p, at=1, len=4.01)\nclip.place(p, at=2, len=2bar)" };
    INFO (window.problem);
    REQUIRE (window.problem.empty());
    window.view->setSize (1600, 1000);
    auto& canvas = window.view->song().timeline();
    const auto& row = canvas.layout.rows().front();
    const auto& blocks = canvas.layout.blocks (0);
    REQUIRE (blocks.size() == 2);
    CHECK (blocks[0].slots == 1.0f);
    window.view->song().viewState().axis = { 4.0, (double) blocks[1].start - 400.0 };
    window.view->song().refresh();

    const auto picture = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, 1.0f);
    const int start = juce::roundToInt (window.view->song().viewState().axis.toX (blocks[1].start)), y = row.y + 6;
    CHECK (picture.getPixelAt (start, y) == color::canvas);
    CHECK (picture.getPixelAt (start - 4, y) != color::canvas);
    CHECK (picture.getPixelAt (start + 4, y) != color::canvas);
}

TEST_CASE ("the choice of what to loop names the bars", "[ui][window]")
{
    test::UiFixture ui { "k = track.add('Kick'); clip.add(k, at=1, len=8bar, notes='1')" };
    ui.view->setSize (1600, 1000);
    auto* bar = test::UiFixture::find<TransportBar> (*ui.view);
    auto* choice = test::UiFixture::find<Dropdown> (*bar);
    REQUIRE (choice != nullptr);
    ui.view->frameClock().tick (1.0);
    CHECK (choice->shownText() == "Song");

    ui.transport.setLoopRange ({ 2 * 15360, 4 * 15360 });
    ui.view->frameClock().tick (1.0);
    CHECK (choice->shownText() == "Bars 3 to 4");
    CHECK (choice->showsAll());

    choice->onChange (1);
    CHECK (ui.transport.loopMode() == LoopMode::song);
    choice->onChange (2);
    CHECK (ui.transport.loopRange() == Transport::Range { 2 * 15360, 4 * 15360 });
}

TEST_CASE ("what is looped is named by what is there", "[ui][window]")
{
    test::UiFixture ui { "k = track.add('Kick'); clip.add(k, at=1, len=2bar, notes='1'); clip.add(k, at=5, len=2bar, notes='1')" };
    ui.view->setSize (1600, 1000);
    auto* choice = test::UiFixture::find<Dropdown> (*test::UiFixture::find<TransportBar> (*ui.view));
    ui.transport.setLoopedClip (2);
    ui.view->frameClock().tick (1.0);
    CHECK (choice->shownText() == "This clip");
    REQUIRE (ui.session.run ("clip.delete(c2)", {}));
    ui.view->frameClock().tick (1.0);
    CHECK (choice->shownText() == "Song");
}

TEST_CASE ("tapping sets the tempo once the taps have stopped, as one step", "[ui][window]")
{
    test::UiFixture ui;
    ui.view->setSize (1600, 1000);
    auto* tap = test::UiFixture::find<TapTempo> (*ui.view);
    REQUIRE (tap != nullptr);
    const auto revision = ui.session.revision();

    // Too few say nothing.
    tap->tap (0.0);
    tap->tap (500.0);
    tap->finish();
    CHECK (ui.session.revision() == revision);

    // After a pause the ones before it no longer count.
    for (double at : { 10000.0, 20000.0, 20402.0, 20798.0, 21200.0 }) tap->tap (at);
    CHECK (tap->heard() == Catch::Approx (150.0).margin (0.01));
    tap->finish();
    CHECK (ui.view->state().scene.tempo() == 150.0);
    CHECK (ui.session.revision() == revision + 1);
}
