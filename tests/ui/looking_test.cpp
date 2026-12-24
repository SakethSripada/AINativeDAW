#include "PaintMarks.h"
#include "UiFixture.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

/** What stays in view, and what a hand on the ruler comes to. */
namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

struct Song : test::UiFixture
{
    Song() : UiFixture (R"(a = track.add('Keys')
b = track.add('Bass')
clip.add(a, at=1, len=4bar, notes='C4@1:4 E4@2:4 G4@3:4')
clip.add(b, at=1, len=2bar, notes='C2@1:4'))")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        axis() = { 96.0, 0.0 };             // a beat is 40 pixels
        view->song().viewState().grid = bar;
        view->song().refresh();
    }

    TimeAxis& axis()                        { return view->song().viewState().axis; }
    ArrangementCanvas& canvas()             { return view->song().timeline(); }
    TimeRuler& ruler()                      { return *find<TimeRuler> (view->song()); }
    NotesView& notes()                      { return dynamic_cast<NotesView&> (*view->views().pane (View::notes)); }

    /** The pitch in the middle of the piano roll. */
    int middlePitch()
    {
        auto& s = notes().viewState();
        return s.rows.pitchAt ((int) (s.scrollY + notes().grid().getHeight() / 2.0));
    }
};
}

TEST_CASE_METHOD (Song, "a pattern shows the pitches it was left at after rows were folded or made higher", "[ui][notes][timeline]")
{
    REQUIRE (session.run ("song.key = 'C major'", {}));
    view->views().open (View::notes);
    view->views().maximize (View::notes, true);
    auto& state = notes().viewState();
    state.scrollY = state.rows.yOf (72) + 6.0 - notes().grid().getHeight() / 2.0;
    REQUIRE (middlePitch() == 72);

    view->state().selectTrack (2);
    view->perform (Action::foldToScale);
    view->state().selectTrack (1);
    CHECK (middlePitch() == 72);

    view->state().selectTrack (2);
    constexpr int height = juce::ModifierKeys::commandModifier | juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier;
    for (int i = 0; i < 6; ++i) notes().grid().mouseWheelMove (event (notes().grid(), { 200, 100 }, { 200, 100 }, height), { 0.0f, 0.5f, false, false, false });
    REQUIRE (state.rows.height > 13);
    view->state().selectTrack (1);
    CHECK (middlePitch() == 72);
    view->perform (Action::foldToScale);
    CHECK (middlePitch() == 72);
}

TEST_CASE_METHOD (Song, "a dragged note paints nothing of the toolbar above it", "[ui][notes][timeline]")
{
    view->views().open (View::notes);
    view->views().maximize (View::notes, true);
    for (int i = 0; i < 60; ++i) frame();
    auto& grid = notes().grid();
    auto& state = notes().viewState();
    const auto& first = grid.notes().front();
    const juce::Point<int> from { state.axis.pixelAt (first.start + first.length / 2), state.rows.yOf (first.pitch) - state.top() + state.rows.height / 2 };
    const auto to = [&] (int rows) { return from.translated (0, rows * state.rows.height); };

    grid.mouseDown (event (grid, from, from));
    grid.mouseDrag (event (grid, to (1), from));
    for (int i = 0; i < 60; ++i) frame();

    test::PaintMarks marks (*view);
    grid.mouseDrag (event (grid, to (2), from));
    frame();
    const auto painted = marks.take();
    CHECK_FALSE (painted.isEmpty());
    const auto pane = view->getLocalArea (&notes(), notes().getLocalBounds()), roll = view->getLocalArea (&grid, grid.getLocalBounds());
    CHECK_FALSE (painted.intersects (pane.withBottom (roll.getY())));
    grid.mouseUp (event (grid, to (2), from));
}

TEST_CASE_METHOD (Song, "both ends of a loop go to the nearest line of the grid", "[ui][timeline]")
{
    const auto on = [&] (Ticks t, int by = 0) { return juce::Point<int> ((int) axis().toX (t) + by, 5); };
    const auto dragged = [&] (juce::Point<int> from, juce::Point<int> to) { drag (ruler(), from, to); return transport.loopRange(); };

    CHECK (dragged (on (2 * bar), on (4 * bar, 1)) == Transport::Range { 2 * bar, 4 * bar });
    CHECK (dragged (on (2 * bar, -3), on (4 * bar, -3)) == Transport::Range { 2 * bar, 4 * bar });
    CHECK (dragged (on (4 * bar, 4), on (2 * bar, 4)) == Transport::Range { 2 * bar, 4 * bar });
    CHECK (dragged (on (2 * bar + beat), on (4 * bar + 3 * beat)) == Transport::Range { 2 * bar, 5 * bar });

    // Within a bar it is that bar, because nothing can't be looped.
    CHECK (dragged (on (2 * bar, 5), on (2 * bar, 30)) == Transport::Range { 2 * bar, 3 * bar });
    CHECK (dragged (on (3 * bar, -5), on (3 * bar, -30)) == Transport::Range { 2 * bar, 3 * bar });
}

TEST_CASE_METHOD (Song, "a click leaves the page turning, and scrolling ends it until the playhead is moved", "[ui][timeline]")
{
    auto& timeline = canvas().timeline;
    const double end = canvas().getWidth() - 1.0;
    const auto turnsPage = [&]
    {
        axis().origin = 0.0;
        timeline.follow (end, true);
        const bool hasTurned = axis().origin > 0.0;
        axis().origin = 0.0;
        return hasTurned;
    };

    REQUIRE (turnsPage());
    const auto* row = canvas().layout.rowOf (1);
    click (canvas(), { 100, row->y + 30 });
    CHECK (view->state().selection.clips().size() == 1);
    CHECK (turnsPage());
    click (ruler(), { 200, 5 });
    CHECK (turnsPage());
    click (ruler(), { 200, ruler().getHeight() - 4 });
    CHECK (turnsPage());

    drag (canvas(), { 600, 300 }, { 500, 300 }, juce::ModifierKeys::middleButtonModifier);
    CHECK_FALSE (turnsPage());
    click (ruler(), { 200, ruler().getHeight() - 4 });
    CHECK (turnsPage());
    canvas().mouseWheelMove (event (canvas(), { 100, 50 }, { 100, 50 }, 0), { 0.0f, -0.1f, false, false, false });
    CHECK_FALSE (turnsPage());
}

TEST_CASE_METHOD (Song, "close hits look the same where a scrolled picture was put together", "[ui][arrangement][timeline]")
{
    std::string hits;
    for (int i = 0; i < 64; ++i) hits += "C4@" + std::to_string (1 + i / 16.0) + ":0.05 ";
    REQUIRE (session.run ("k = track.add('Hat'); clip.add(k, at=1, len=40bar, notes='" + hits + "')", {}));
    view->song().refresh();
    axis() = { 811.0, 0.0 };                // a sixteenth of a beat is about a pixel

    const auto look = [&]
    {
        juce::Image image (juce::Image::ARGB, canvas().getWidth(), canvas().getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (image);
        canvas().getCachedComponentImage()->paint (g);
        return image;
    };

    canvas().repaint();
    look();
    for (const float by : { -37.0f, -51.0f, -5.0f, 23.0f, 40.0f, -90.0f })
    {
        canvas().mouseWheelMove (event (canvas(), { 100, 50 }, { 100, 50 }, 0), { by / 512.0f, 0.0f, false, true, false });
        const auto kept = look();
        canvas().repaint();
        const auto fresh = look();
        int different = 0;
        for (int y = 0; y < kept.getHeight(); ++y)
            for (int x = 0; x < kept.getWidth(); ++x) different += kept.getPixelAt (x, y) != fresh.getPixelAt (x, y) ? 1 : 0;
        INFO ("after scrolling by " << by);
        CHECK (different == 0);
    }
}
