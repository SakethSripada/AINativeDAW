#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

struct Keys : UiFixture
{
    Keys() : UiFixture ("k = track.add('Keys'); clip.add(k, at=1, len=2bar, notes='C4@1:1 E4@2:1 G4@3:1 | -')")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (View::notes);
        view->views().maximize (View::notes, true);
        notesView().viewState().axis = { 48.0, 0.0 };       // a beat is 80 pixels
        notesView().viewState().grid = beat / 4;
    }

    NotesView& notesView()                  { return dynamic_cast<NotesView&> (*view->views().pane (View::notes)); }
    NotesCanvas& grid()                     { return notesView().grid(); }
    const NoteList& notes()                 { return view->state().scene.pattern (1)->notes.at (1); }
    ui::Selection& selection()              { return view->state().selection; }

    juce::Point<int> at (Ticks t, int pitch)
    {
        auto& s = notesView().viewState();
        return { juce::roundToInt (s.axis.toX (t)), s.rows.yOf (pitch) - s.top() + s.rows.height / 2 };
    }

    static constexpr int left = juce::ModifierKeys::leftButtonModifier, shift = left | juce::ModifierKeys::shiftModifier;
};
}

TEST_CASE_METHOD (Keys, "a note is found by its body and edges", "[ui][notes]")
{
    CHECK (grid().hitTest (at (beat / 2, 60).toFloat()).zone == NotesCanvas::Zone::body);
    CHECK (grid().hitTest (at (0, 60).translated (2, 0).toFloat()).zone == NotesCanvas::Zone::start);
    CHECK (grid().hitTest (at (beat, 60).translated (-2, 0).toFloat()).zone == NotesCanvas::Zone::end);
    CHECK_FALSE (grid().hitTest (at (beat, 60).translated (2, 0).toFloat()));
    CHECK_FALSE (grid().hitTest (at (beat / 2, 61).toFloat()));
}

TEST_CASE_METHOD (Keys, "clicking empty space adds a note like the last one", "[ui][notes]")
{
    click (grid(), at (beat + 5 * 48, 64));                         // selects E4 and takes its length
    selection().setNotes ({});
    click (grid(), at (5 * beat + 300, 67));
    REQUIRE (notes().size() == 4);
    CHECK (notes()[3].start == 5 * beat);
    CHECK (notes()[3].pitch == 67);
    CHECK (notes()[3].length == beat);

    // Whatever is selected, the next click adds again.
    selection().setNotes ({ { 1, 1, 0, 60 } });
    click (grid(), at (6 * beat, 67));
    CHECK (notes().size() == 5);
    CHECK (selection().notes() == std::vector { NoteKey { 1, 1, 6 * beat, 67 } });
}

TEST_CASE_METHOD (Keys, "dragging moves the selected notes in time and pitch", "[ui][notes][gesture]")
{
    const auto revision = session.revision();
    selection().setNotes ({ { 1, 1, 0, 60 }, { 1, 1, beat, 64 } });
    drag (grid(), at (beat / 2, 60), at (beat + beat / 2, 62));
    CHECK (notes()[0].start == beat);
    CHECK (notes()[0].pitch == 62);
    CHECK (notes()[1].start == 2 * beat);
    CHECK (notes()[1].pitch == 66);
    CHECK (selection().notes().size() == 2);
    CHECK (selection().hasNote ({ 1, 1, beat, 62 }));
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (notes()[0].pitch == 60);
}

TEST_CASE_METHOD (Keys, "canceling a drag gives the notes and the selection back", "[ui][notes][gesture]")
{
    drag (grid(), at (beat / 2, 60), at (3 * beat, 65), left, false);
    CHECK (notes()[0].start != 0);
    CHECK (view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (notes()[0].start == 0);
    CHECK (selection().hasNote ({ 1, 1, 0, 60 }));
}

TEST_CASE_METHOD (Keys, "Shift copies, an edge resizes, another key changes velocity", "[ui][notes][gesture]")
{
    drag (grid(), at (beat / 2, 60), at (4 * beat + beat / 2, 60), shift);
    REQUIRE (notes().size() == 4);
    CHECK (notes()[3].start == 4 * beat);

    const auto edge = at (beat, 60).translated (-2, 0);
    drag (grid(), edge, edge.translated (40, 0));
    CHECK (notes()[0].length == beat + beat / 2);

    drag (grid(), at (beat / 2, 60), at (beat / 2, 60).translated (0, 30), leavesGrid);
    CHECK (notes()[0].velocity == 80);
    CHECK (notes()[0].start == 0);
}

TEST_CASE_METHOD (Keys, "the right button erases along the way", "[ui][notes][gesture]")
{
    grid().mouseDown (event (grid(), at (beat / 2, 60), at (beat / 2, 60), juce::ModifierKeys::rightButtonModifier));
    grid().mouseDrag (event (grid(), at (beat + beat / 2, 64), at (beat / 2, 60), juce::ModifierKeys::rightButtonModifier));
    grid().mouseUp (event (grid(), at (beat + beat / 2, 64), at (beat / 2, 60), juce::ModifierKeys::rightButtonModifier));
    REQUIRE (notes().size() == 1);
    CHECK (notes()[0].pitch == 67);
}

TEST_CASE_METHOD (Keys, "note keys act on the selection", "[ui][notes]")
{
    view->perform (Action::selectAll);
    CHECK (selection().notes().size() == 3);
    view->perform (Action::octaveUp);
    CHECK (notes()[0].pitch == 72);
    view->perform (Action::nudgeRight);
    CHECK (notes()[0].start == beat / 4);
    view->perform (Action::duplicate);
    REQUIRE (notes().size() == 6);
    CHECK (notes()[3].start == bar + beat / 4);
    view->perform (Action::remove);
    CHECK (notes().size() == 3);
    view->perform (Action::undo);
    CHECK (notes().size() == 6);
}

TEST_CASE_METHOD (Keys, "folded rows move notes along the scale", "[ui][notes]")
{
    REQUIRE (session.setProperty ({ Kind::song, 0 }, "key", "C"));
    view->perform (Action::foldToScale);
    selection().setNotes ({ { 1, 1, beat, 64 } });
    view->perform (Action::nudgeUp);
    CHECK (notes()[1].pitch == 65);
    view->perform (Action::nudgeUp);
    CHECK (notes()[1].pitch == 67);
}

TEST_CASE_METHOD (Keys, "a marquee selects what it touches", "[ui][notes]")
{
    drag (grid(), at (3 * beat + 300, 69), at (beat + 100, 63), left | juce::ModifierKeys::commandModifier);
    CHECK (selection().notes().size() == 2);
    CHECK (notes().size() == 3);

    view->perform (Action::pointerTool);
    drag (grid(), at (3 * beat + 300, 69), at (100, 58));
    CHECK (selection().notes().size() == 3);
}

TEST_CASE_METHOD (Keys, "a note becomes a slide of the one before it, which is held until its end", "[ui][notes]")
{
    selection().setNotes ({ { 1, 1, beat, 64 } });
    view->perform (Action::slideNotes);
    CHECK (notes()[1].slide);
    CHECK (notes()[0].length == 2 * beat);
    CHECK (edits::bentBy (notes(), notes()[1]) == std::vector { 60 });
    CHECK (selection().notes().size() == 1);

    // The next one goes on from where this one went.
    selection().setNotes ({ { 1, 1, 2 * beat, 67 } });
    view->perform (Action::slideNotes);
    CHECK (notes()[0].length == 3 * beat);
    CHECK (edits::bentBy (notes(), notes()[2]) == std::vector { 64 });

    // Both together go back to what they were.
    view->perform (Action::selectAll);
    selection().setNotes ({ { 1, 1, beat, 64 }, { 1, 1, 2 * beat, 67 } });
    view->perform (Action::slideNotes);
    CHECK (notes() == NoteList { { 0, 60, beat }, { beat, 64, beat }, { 2 * beat, 67, beat } });

    // The first has nothing before it.
    juce::String said;
    view->state().onProblem = [&] (juce::String text) { said = text; };
    selection().setNotes ({ { 1, 1, 0, 60 } });
    view->perform (Action::slideNotes);
    CHECK_FALSE (notes()[0].slide);
    CHECK (said.contains ("the note before it"));
}
