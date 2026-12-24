#include "PaintMarks.h"
#include "UiFixture.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat;

/** Lets things move for as long as a test lasts. */
struct Moving
{
    Moving()        { motion::isReduced = false; }
    ~Moving()       { motion::isReduced = true; }
};

struct Flight
{
    const Moving moving;
    NoteMotion notes;
    PitchRows rows;

    static Note note (Ticks start, int pitch, Ticks length = beat)     { Note n; n.start = start; n.pitch = pitch; n.length = length; return n; }

    void run (double seconds)           { for (double t = 0.0; t < seconds; t += 1.0 / 120.0) notes.step (1.0 / 120.0, 48.0, [] (const auto&, const auto&, bool) { return true; }); }
    void step()                         { run (1.0 / 240.0); }
};

struct Roll : test::UiFixture
{
    const Moving moving;

    Roll() : UiFixture ("k = track.add('Keys'); clip.add(k, at=1, len=4bar, notes='C4@1:1 E4@2:1 G4@3:1 | - | - | -')")
    {
        motion::isReduced = false;
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (View::notes);
        view->views().maximize (View::notes, true);
        state().axis = { 48.0, 0.0 };       // a beat is 80 pixels
        state().grid = beat / 4;
        settle();
    }

    NotesView& pane()                       { return dynamic_cast<NotesView&> (*view->views().pane (View::notes)); }
    NotesState& state()                     { return pane().viewState(); }
    NotesCanvas& grid()                     { return pane().grid(); }
    const NoteList& notes()                 { return grid().notes(); }
    std::optional<NoteMotion::Look> look (Ticks t, int pitch)       { return state().motion.of ({ t, pitch }); }
    juce::Point<int> at (Ticks t, int pitch)    { return { juce::roundToInt (state().axis.toX (t)), state().rows.yOf (pitch) - state().top() + state().rows.height / 2 }; }
    void settle()                           { for (int i = 0; i < 120; ++i) frame(); }
};
}

TEST_CASE_METHOD (Flight, "a chord that moves keeps each note's own way, also where one lands on another's place", "[ui][notes][motion]")
{
    const NoteList before { note (0, 60), note (0, 64) }, after { note (0, 64), note (0, 68) };
    const auto expected = notes.expect ({ { { 0, 60 }, { 0, 64 } }, { { 0, 64 }, { 0, 68 } } });
    notes.change (before, after, rows, true);
    CHECK (notes.of ({ 0, 64 })->row == 127 - 60);
    CHECK (notes.of ({ 0, 68 })->row == 127 - 64);

    step();
    CHECK (notes.of ({ 0, 64 })->row < 127 - 60);
    CHECK (notes.of ({ 0, 64 })->row > 127 - 64);
    run (0.4);
    CHECK_FALSE (notes.isMoving());
}

TEST_CASE_METHOD (Flight, "a note that another lands on fades away under it", "[ui][notes][motion]")
{
    const auto expected = notes.expect ({ { { 0, 60 } }, { { beat, 60 } } });
    notes.change ({ note (0, 60), note (beat, 60) }, { note (beat, 60) }, rows, true);
    int leaving = 0;
    notes.eachLeaving ([&] (const auto& look, const auto&) { ++leaving; CHECK (look.start == (double) beat); });
    CHECK (leaving == 1);
    CHECK (notes.of ({ beat, 60 })->start == 0.0);
}

TEST_CASE_METHOD (Flight, "what a hand adds grows, and what it takes away shrinks", "[ui][notes][motion]")
{
    const NoteList none, one { note (0, 60) };
    notes.change (none, one, rows, true);
    CHECK (notes.of ({ 0, 60 })->size == 0.72);
    CHECK (notes.of ({ 0, 60 })->light == 1.0);
    CHECK (notes.of ({ 0, 60 })->alpha == 1.0);
    run (motion::time::appear);
    CHECK (notes.of ({ 0, 60 })->size > 0.98);
    CHECK (notes.of ({ 0, 60 })->light > 0.02);
    run (1.0);
    CHECK_FALSE (notes.isMoving());

    notes.change (one, none, rows, true);
    CHECK_FALSE (notes.of ({ 0, 60 }));
    run (motion::time::vanish / 2);
    int leaving = 0;
    notes.eachLeaving ([&] (const auto& look, const auto&) { ++leaving; CHECK (look.size < 0.95); CHECK (look.alpha < 0.6); });
    CHECK (leaving == 1);
    run (0.4);
    CHECK_FALSE (notes.isMoving());
}

TEST_CASE_METHOD (Flight, "a change that comes from elsewhere fades in place and never flies", "[ui][notes][motion]")
{
    const NoteList before { note (0, 60) }, after { note (beat, 72) };
    notes.change (before, after, rows, false);
    const auto look = notes.of ({ beat, 72 });
    REQUIRE (look);
    CHECK (look->start == (double) beat);
    CHECK (look->row == 127 - 72);
    CHECK (look->size == 1.0);
    CHECK (look->alpha == 0.0);
    CHECK (look->light == 1.0);
}

TEST_CASE_METHOD (Flight, "with reduced motion notes are at their places and only fade", "[ui][notes][motion]")
{
    motion::isReduced = true;
    const auto expected = notes.expect ({ { { 0, 60 } }, { { beat, 62 } } });
    notes.change ({ note (0, 60) }, { note (beat, 62), note (2 * beat, 65) }, rows, true);
    CHECK (notes.of ({ beat, 62 })->start == (double) beat);
    CHECK (notes.of ({ 2 * beat, 65 })->size == 1.0);
    CHECK (notes.of ({ 2 * beat, 65 })->light == 1.0);
}

TEST_CASE_METHOD (Flight, "when a whole pattern changes nothing moves", "[ui][notes][motion]")
{
    NoteList many;
    for (int i = 0; i <= NoteMotion::most; ++i) many.push_back (note (i * beat, 60));
    notes.change ({}, many, rows, true);
    CHECK_FALSE (notes.isMoving());
}

TEST_CASE ("an edit is followed by its pitches if it keeps them, and else by its order", "[ui][notes][motion]")
{
    // Quantizing puts the higher note first.
    const auto kept = actBetween ({ Flight::note (10, 64), Flight::note (20, 60) }, { Flight::note (0, 60), Flight::note (0, 64) }, 0.1);
    CHECK (kept.from == std::vector<NotePlace> { { 20, 60 }, { 10, 64 } });
    CHECK (kept.to == std::vector<NotePlace> { { 0, 60 }, { 0, 64 } });

    const auto moved = actBetween ({ Flight::note (0, 60), Flight::note (0, 64) }, { Flight::note (0, 64), Flight::note (0, 68) }, 0.1);
    CHECK (moved.from.front() == NotePlace { 0, 60 });
    CHECK (moved.to.front() == NotePlace { 0, 64 });
    CHECK (actBetween ({ Flight::note (0, 60) }, {}, 0.1).from.empty());
}

//==============================================================================
TEST_CASE_METHOD (Roll, "a dragged note glides to each step while the project is there already", "[ui][notes][motion][gesture]")
{
    drag (grid(), at (beat / 2, 60), at (beat / 2 + beat / 4, 60), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (notes()[0].start == beat / 4);
    const auto first = look (beat / 4, 60);
    REQUIRE (first);
    CHECK (first->start > 0.0);
    CHECK (first->start < (double) beat / 4);

    // The next step goes on from where the note is seen, and not from the grid.
    grid().mouseDrag (event (grid(), at (beat, 60), at (beat / 2, 60)));
    frame();
    const auto second = look (beat / 2, 60);
    REQUIRE (second);
    CHECK (second->start > first->start);
    CHECK (second->start < (double) beat / 2);

    for (int i = 0; i < 10; ++i) frame();
    CHECK_FALSE (look (beat / 2, 60).has_value());

    // Escape takes the project back at once, and the note glides home.
    CHECK (grid().cancelDrag());
    CHECK (notes()[0].start == 0);
    REQUIRE (look (0, 60));
    CHECK (look (0, 60)->start == (double) beat / 2);
    frame();
    CHECK (look (0, 60)->start < (double) beat / 2);
}

TEST_CASE_METHOD (Roll, "undo fades and lights, keys glide", "[ui][notes][motion]")
{
    view->state().selection.setNotes ({ { 1, 1, 0, 60 } });
    view->perform (Action::nudgeUp);
    REQUIRE (look (0, 61));
    CHECK (look (0, 61)->row == 127 - 60);
    CHECK (look (0, 61)->alpha == 1.0);
    settle();

    view->perform (Action::undo);
    REQUIRE (look (0, 60));
    CHECK (look (0, 60)->row == 127 - 60);
    CHECK (look (0, 60)->alpha == 0.0);
    settle();

    // An agent's work is shown the same way.
    REQUIRE (session.run ("notes.set(pat1, 'C5@1:2 E4@2:1')", {}));
    REQUIRE (look (0, 72));
    CHECK (look (0, 72)->light == 1.0);
    CHECK_FALSE (look (beat, 64).has_value());
}

TEST_CASE_METHOD (Roll, "one second after any action nothing is painted", "[ui][notes][motion]")
{
    const auto isStill = [&]
    {
        settle();
        test::PaintMarks marks (*view);
        for (int i = 0; i < 30; ++i) frame();
        return marks.isEmpty();
    };
    view->state().hints.setLearned ("9 9 9 9 9");
    settle();

    click (grid(), at (5 * beat, 65));
    REQUIRE (notes().size() == 4);
    CHECK (isStill());
    drag (grid(), at (5 * beat, 65).translated (6, 0), at (6 * beat, 68));
    CHECK (isStill());
    view->perform (Action::remove);
    CHECK (isStill());
    view->perform (Action::undo);
    CHECK (isStill());
    view->perform (Action::quantize);
    CHECK (isStill());
    view->perform (Action::sliceTool);
    click (grid(), at (beat / 2, 60));
    REQUIRE (notes().size() == 5);
    CHECK (isStill());
}

TEST_CASE_METHOD (Roll, "a moving note marks only itself", "[ui][notes][motion]")
{
    view->state().hints.setLearned ("9 9 9 9 9");
    drag (grid(), at (beat / 2, 60), at (beat / 2 + 40, 60), juce::ModifierKeys::leftButtonModifier, false);
    settle();
    grid().mouseDrag (event (grid(), at (beat / 2 + 2 * beat / 4 * 2, 60), at (beat / 2, 60)));
    test::PaintMarks marks (*view);
    frame();
    juce::Rectangle<int> inGrid;
    const auto toolbar = view->getLocalArea (&pane(), pane().getLocalBounds().withHeight (size::toolbar));
    for (auto& r : marks.take())
    {
        CHECK_FALSE (r.intersects (toolbar));
        if (const auto part = grid().getLocalArea (view.get(), r).getIntersection (grid().getLocalBounds()); ! part.isEmpty()) inGrid = inGrid.isEmpty() ? part : inGrid.getUnion (part);
    }
    CHECK_FALSE (inGrid.isEmpty());
    CHECK (inGrid.getWidth() < 320);
    CHECK (inGrid.getHeight() < 60);
    grid().cancelDrag();
}
