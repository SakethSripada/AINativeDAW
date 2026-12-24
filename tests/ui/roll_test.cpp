#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;
constexpr int left = juce::ModifierKeys::leftButtonModifier, shift = left | juce::ModifierKeys::shiftModifier, alt = left | juce::ModifierKeys::altModifier,
              right = juce::ModifierKeys::rightButtonModifier;

/** A passage of two bars that fills a clip of eight, a bass beside it, and later a clip on the first track. */
struct Roll : test::UiFixture
{
    explicit Roll (const std::string& script = R"(a = track.add('Keys')
b = track.add('Bass')
p = pattern.add(a, len=2bar, notes='C4@1:1 E4@2:1 G4@3:1 | -')
clip.place(p, at=1, len=8bar)
clip.add(b, at=1, len=2bar, notes='C2@1:4'))") : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (View::notes);
        view->views().maximize (View::notes, true);
        state().axis = { 96.0, 0.0 };       // a beat is 40 pixels
        state().grid = beat / 4;
    }

    NotesView& pane()                       { return dynamic_cast<NotesView&> (*view->views().pane (View::notes)); }
    NotesState& state()                     { return pane().viewState(); }
    NotesCanvas& grid()                     { return pane().grid(); }
    const NoteList& notes()                 { return grid().notes(); }
    const PatternItem& pattern()            { return *view->state().scene.pattern (1); }
    ui::Selection& selection()              { return view->state().selection; }
    juce::Point<int> at (Ticks t, int pitch)    { return { juce::roundToInt (state().axis.toX (t)), state().rows.yOf (pitch) - state().top() + state().rows.height / 2 }; }
    void hover (juce::Point<int> p, int mods = 0)       { grid().mouseMove (event (grid(), p, p, mods)); }

    void press (juce::Point<int> p, int clicks = 1)
    {
        grid().mouseDown (event (grid(), p, p, left, clicks));
        grid().mouseUp (event (grid(), p, p, left, clicks));
        if (clicks == 2) grid().mouseDoubleClick (event (grid(), p, p, left, clicks));
    }
};
}

TEST_CASE_METHOD (Roll, "adding, moving, resizing and adding again needs no click in between", "[ui][notes][roll]")
{
    state().nextLength = beat;
    click (grid(), at (4 * beat + 200, 65));
    REQUIRE (notes().size() == 4);
    drag (grid(), at (4 * beat + beat / 2, 65), at (5 * beat + beat / 2, 67));
    CHECK (notes().back().start == 5 * beat);
    CHECK (notes().back().pitch == 67);

    const auto end = at (6 * beat, 67).translated (-3, 0);
    drag (grid(), end, end.translated (20, 0));
    CHECK (notes().back().length == beat + beat / 2);
    click (grid(), at (4 * beat + 200, 62));
    REQUIRE (notes().size() == 5);
    CHECK (notes()[3].length == beat + beat / 2);           // like the one before
    CHECK (selection().notes().size() == 1);

    // What was just added is what Delete takes.
    view->perform (Action::remove);
    CHECK (notes().size() == 4);
}

TEST_CASE_METHOD (Roll, "a note is there with the press, and follows up and down until it is let go", "[ui][notes][roll][gesture]")
{
    const auto from = at (4 * beat + 200, 65);
    const int revision = session.revision();
    grid().mouseDown (event (grid(), from, from));
    REQUIRE (notes().size() == 4);
    grid().mouseDrag (event (grid(), from.translated (2, -3 * state().rows.height), from));
    frame();
    CHECK (notes()[3].pitch == 68);
    CHECK (notes()[3].start == 4 * beat);
    grid().mouseUp (event (grid(), from.translated (2, -3 * state().rows.height), from));
    CHECK (session.revision() == revision + 1);

    grid().mouseDown (event (grid(), from, from));
    CHECK (notes().size() == 5);
    CHECK (grid().cancelDrag());
    CHECK (notes().size() == 4);
}

TEST_CASE_METHOD (Roll, "a note that is drawn ends where the pointer is, whatever length the last one had", "[ui][notes][roll][gesture]")
{
    state().nextLength = 3 * beat;
    drag (grid(), at (4 * beat, 65).translated (3, 0), at (5 * beat, 65));
    REQUIRE (notes().size() == 4);
    CHECK (notes().back().start == 4 * beat);
    CHECK (notes().back().length == beat);

    // A click takes that length.
    click (grid(), at (6 * beat, 67).translated (3, 0));
    CHECK (notes().back().length == beat);
}

TEST_CASE_METHOD (Roll, "two quick presses on an empty place add one note and open nothing", "[ui][notes][roll]")
{
    int opened = 0;
    grid().onOpenValues = [&] (auto&, auto) { ++opened; };
    const auto place = at (4 * beat + 200, 65);
    press (place);
    press (place, 2);
    CHECK (notes().size() == 4);
    CHECK (opened == 0);

    // On a note that was there before they open its values.
    press (place);
    press (place, 2);
    CHECK (notes().size() == 4);
    CHECK (opened == 1);
}

TEST_CASE_METHOD (Roll, "the pointer selects, adds only with a double-click and has a menu", "[ui][notes][roll]")
{
    int menus = 0;
    grid().onMenu = [&] { ++menus; };
    view->perform (Action::pointerTool);
    CHECK (state().tool == NoteTool::pointer);
    CHECK (view->state().tool() == Tool::pointer);

    const auto place = at (4 * beat + 200, 65);
    selection().setNotes ({ { 1, 1, 0, 60 } });
    press (place);
    CHECK (notes().size() == 3);
    CHECK (selection().notes().empty());
    press (place, 2);
    CHECK (notes().size() == 4);

    click (grid(), at (beat / 2, 60), right);
    CHECK (notes().size() == 4);
    CHECK (menus == 1);
    CHECK (selection().hasNote ({ 1, 1, 0, 60 }));
}

TEST_CASE_METHOD (Roll, "the editor and the song each have their own tool", "[ui][notes][roll]")
{
    CHECK (state().tool == NoteTool::draw);
    view->perform (Action::sliceTool);
    CHECK (state().tool == NoteTool::slice);
    CHECK (view->state().tool() == Tool::pointer);
    view->perform (Action::paintTool);
    CHECK (state().tool == NoteTool::paint);

    // The key that chooses the mute tool of the song mutes here at once.
    selection().setNotes ({ { 1, 1, 0, 60 } });
    view->perform (Action::muteSelection);
    CHECK (notes()[0].mute);
    CHECK (view->state().tool() == Tool::pointer);
    selection().setNotes ({});
    view->perform (Action::muteSelection);           // nothing, and not everything
    CHECK (notes()[0].mute);
    CHECK_FALSE (notes()[1].mute);

    view->perform (Action::showArrangement);
    view->perform (Action::sliceTool);
    CHECK (view->state().tool() == Tool::slice);
    CHECK (state().tool == NoteTool::paint);
}

TEST_CASE_METHOD (Roll, "painting puts a note in every step it crosses, however fast", "[ui][notes][roll][gesture]")
{
    const auto from = at (4 * beat + 50, 70), to = at (6 * beat - 50, 71);
    const int revision = session.revision();
    grid().mouseDown (event (grid(), from, from, shift));
    grid().mouseDrag (event (grid(), to, from, shift));         // in one jump
    grid().mouseUp (event (grid(), to, from, shift));
    REQUIRE (notes().size() == 3 + 8);
    for (int i = 0; i < 8; ++i)
    {
        CHECK (notes()[(std::size_t) i + 3].start == 4 * beat + i * beat / 4);
        CHECK (notes()[(std::size_t) i + 3].pitch == 70);
    }
    CHECK (session.revision() == revision + 1);

    // Steps that have a note there keep it.
    view->perform (Action::paintTool);
    drag (grid(), at (4 * beat + 50, 60), at (50, 60));
    CHECK (notes()[0].length == beat);
    CHECK (std::count_if (notes().begin(), notes().end(), [] (auto& n) { return n.pitch == 60; }) == 1 + 13);
}

TEST_CASE_METHOD (Roll, "a cut goes exactly where the line stands", "[ui][notes][roll][gesture]")
{
    view->perform (Action::sliceTool);
    const auto place = at (beat / 2 + 100, 60);
    hover (place);
    click (grid(), place);
    REQUIRE (notes().size() == 4);
    CHECK (notes()[0].length == beat / 2);
    CHECK (notes()[1].start == beat / 2);
    CHECK (notes()[1].length == beat / 2);

    // Near the end of a note the grid would give no cut at all.
    CHECK (edits::cutPlace ({ .start = 0, .length = beat }, beat - 10, beat / 4) == 3 * beat / 4);
    CHECK (edits::cutPlace ({ .start = 0, .length = beat }, 10, beat / 4) == beat / 4);
    CHECK (edits::cutPlace ({ .start = 0, .length = beat / 8 }, 100, beat / 4) == 100);
}

TEST_CASE_METHOD (Roll, "a slanted cut goes through every note on its way", "[ui][notes][roll][gesture]")
{
    REQUIRE (session.run ("notes.set(pat1, '[C4 E4 G4]@1:4')", {}));
    view->perform (Action::sliceTool);
    drag (grid(), at (beat, 69), at (3 * beat, 58));
    REQUIRE (notes().size() == 6);
    CHECK (notes()[3].pitch == 67);                 // the higher ones are cut first
    CHECK (notes()[3].start < notes()[4].start);
    CHECK (notes()[4].start < notes()[5].start);
    CHECK (notes()[5].pitch == 60);
}

TEST_CASE_METHOD (Roll, "the right button deletes along its line, but not right after scrolling by touch", "[ui][notes][roll][gesture]")
{
    // In one jump over E4, from C4 to G4.
    REQUIRE (session.run ("notes.set(pat1, 'C4@1:1 E4@2:1 G#4@3:1')", {}));
    const auto from = at (beat / 2, 60), to = at (2 * beat + beat / 2, 68);
    grid().mouseDown (event (grid(), from, from, right));
    grid().mouseDrag (event (grid(), to, from, right));
    grid().mouseUp (event (grid(), to, from, right));
    CHECK (notes().empty());
    view->perform (Action::undo);
    REQUIRE (notes().size() == 3);

    grid().mouseWheelMove (event (grid(), from, from, 0), { 0.0f, 0.001f, false, true, false });
    click (grid(), at (beat / 2, 60), right);
    CHECK (notes().size() == 3);
}

TEST_CASE_METHOD (Roll, "the outline shows exactly the note that a press adds", "[ui][notes][roll]")
{
    const auto place = at (5 * beat + 700, 66);
    hover (place);
    CHECK (state().pointedPitch == 66);
    const auto promised = grid().newNoteAt (place.toFloat(), {});
    REQUIRE (promised);
    click (grid(), place);
    CHECK (notes().back() == promised->note);
    CHECK (state().pointedPitch == -1);
}

TEST_CASE_METHOD (Roll, "Shift after the press keeps a drag straight, Alt leaves the grid", "[ui][notes][roll][gesture]")
{
    const auto from = at (beat / 2, 60);
    grid().mouseDown (event (grid(), from, from));
    grid().mouseDrag (event (grid(), from.translated (40, -state().rows.height), from));
    grid().mouseDrag (event (grid(), from.translated (40, -state().rows.height), from, shift));
    frame();
    CHECK (notes().size() == 3);
    CHECK (notes()[0].pitch == 60);

    grid().mouseDrag (event (grid(), from.translated (23, 0), from, alt));
    frame();
    CHECK (notes()[0].start == 23 * 96);
    grid().mouseUp (event (grid(), from.translated (23, 0), from, alt));
}

TEST_CASE_METHOD (Roll, "Alt and the wheel change a note's velocity, and the row height beside it", "[ui][notes][roll]")
{
    const auto turn = [&] (juce::Point<int> p) { grid().mouseWheelMove (event (grid(), p, p, juce::ModifierKeys::altModifier), { 0.0f, 0.2f, false, false, false }); };
    const int height = state().rows.height;
    turn (at (beat / 2, 60));
    CHECK (notes()[0].velocity == 104);
    CHECK (state().rows.height == height);
    turn (at (6 * beat, 60));
    CHECK (state().rows.height == height + 1);
}

//==============================================================================
TEST_CASE ("a pattern grows by doubling, or to the length of its clip", "[ui][notes][roll]")
{
    CHECK (edits::lengthToReach (4 * bar, 4 * bar, 4 * bar) == 8 * bar);         // never five
    CHECK (edits::lengthToReach (4 * bar, 4 * bar, 32 * bar) == 8 * bar);
    CHECK (edits::lengthToReach (9 * bar, 4 * bar, 32 * bar) == 16 * bar);
    CHECK (edits::lengthToReach (4 * bar + 5, 2 * bar, 6 * bar) == 6 * bar);
    CHECK (edits::lengthToReach (4 * bar, 4 * bar, 6 * bar) == 8 * bar);         // six isn't a round of four

    const NoteList once { { .start = 0, .pitch = 60, .length = beat }, { .start = 3 * beat, .pitch = 62, .length = 2 * beat } };
    const auto twice = edits::repeated (once, bar, 2 * bar);
    REQUIRE (twice.size() == 4);
    CHECK (twice[1].length == beat);
    CHECK (twice[2].start == bar);
    CHECK (twice[3].start == bar + 3 * beat);
}

TEST_CASE_METHOD (Roll, "writing in a repeat keeps the song as it sounds, in one step", "[ui][notes][roll][extend]")
{
    const int revision = session.revision();
    const auto place = at (2 * bar + beat, 72);
    const auto promised = grid().newNoteAt (place.toFloat(), {});
    REQUIRE (promised);
    REQUIRE (promised->growth);
    CHECK (promised->growth->text == "Write bars 3 to 4 separately");
    click (grid(), place);
    CHECK (pattern().length == 4 * bar);
    REQUIRE (notes().size() == 7);
    CHECK (std::count_if (notes().begin(), notes().end(), [] (auto& n) { return n.pitch == 60; }) == 2);
    CHECK (view->state().scene.clip (1)->length == 8 * bar);
    CHECK (session.revision() == revision + 1);

    REQUIRE (session.undo());
    CHECK (pattern().length == 2 * bar);
    CHECK (notes().size() == 3);
}

TEST_CASE_METHOD (Roll, "writing behind the end of the clip makes it longer, unless another is in the way", "[ui][notes][roll][extend]")
{
    REQUIRE (session.run ("clip.trim(c1, end=3)", {}));
    const auto place = at (2 * bar + beat, 72);
    const auto promised = grid().newNoteAt (place.toFloat(), {});
    REQUIRE (promised);
    CHECK (promised->growth->text == "Make the clip 4 bars long");
    grid().mouseDown (event (grid(), place, place));
    CHECK (view->state().scene.clip (1)->length == 4 * bar);
    CHECK (grid().cancelDrag());
    CHECK (view->state().scene.clip (1)->length == 2 * bar);
    CHECK (pattern().length == 2 * bar);

    REQUIRE (session.run ("clip.add(t1, at=4, len=1bar, notes='C5@1')", {}));
    view->state().selection.setPattern (1);
    CHECK_FALSE (grid().newNoteAt (place.toFloat(), {}));
    click (grid(), place);
    CHECK (pattern().length == 2 * bar);
    CHECK (notes().size() == 3);
}

//==============================================================================
TEST_CASE_METHOD (Roll, "notes are pasted in the bar of the playhead, also while nothing plays", "[ui][notes][roll]")
{
    REQUIRE (session.run ("clip.trim(c1, end=3)", {}));
    selection().setNotes ({ { 1, 1, 0, 60 } });
    view->perform (Action::copy);
    transport.setPosition (bar);
    CHECK (view->state().positionInPattern (1) == bar);
    CHECK_FALSE (view->state().playedPosition (1));
    view->perform (Action::paste);
    REQUIRE (notes().size() == 4);
    CHECK (notes().back().start == bar);
    CHECK (notes().back().pitch == 60);

    // Behind the end the clip becomes longer, in the same step.
    const auto steps = session.undoableSteps().size();
    transport.setPosition (2 * bar);
    view->perform (Action::paste);
    CHECK (view->state().scene.clip (1)->length == 4 * bar);
    CHECK (std::ranges::any_of (notes(), [] (auto& n) { return n.start == 2 * bar && n.pitch == 60; }));
    CHECK (session.undoableSteps().size() == steps + 1);
}

TEST_CASE_METHOD (Roll, "the velocity lane folds, and opens when a velocity is changed", "[ui][notes][roll]")
{
    auto& lane = *find<VelocityLane> (pane());
    auto& header = *find<VelocityHeader> (pane());
    CHECK (lane.getHeight() > VelocityLane::foldedHeight);
    const int top = state().top(), height = grid().getHeight();

    click (header, { 20, 10 });
    CHECK (lane.getHeight() == VelocityLane::foldedHeight);
    CHECK (grid().getHeight() > height);
    CHECK (state().top() == top);                           // the rows stay

    drag (grid(), at (beat / 2, 60), at (beat / 2, 60).translated (0, 30), alt);
    CHECK (notes()[0].velocity == 80);
    CHECK (lane.getHeight() > VelocityLane::foldedHeight);
    CHECK (grid().getHeight() == height);

    click (header, { 20, 10 });
    click (lane, { 200, 10 });
    CHECK (grid().getHeight() == height);
    CHECK (notes()[0].velocity == 80);
}

TEST_CASE_METHOD (Roll, "while the velocity lane slides the grid is laid out once", "[ui][notes][roll][motion]")
{
    motion::isReduced = false;
    auto& lane = *find<VelocityLane> (pane());
    auto& header = *find<VelocityHeader> (pane());
    const int height = grid().getHeight(), top = lane.getY();

    click (header, { 20, 10 });
    const int folded = grid().getHeight();
    CHECK (folded > height);                                // it is there before the lane leaves
    CHECK (lane.getY() == top);
    for (int i = 0; i < 5; ++i) frame();
    CHECK (lane.getY() > top);
    CHECK (grid().getHeight() == folded);
    for (int i = 0; i < 60; ++i) frame();
    CHECK (lane.getHeight() == VelocityLane::foldedHeight);

    click (header, { 20, 10 });
    for (int i = 0; i < 5; ++i) frame();
    CHECK (grid().getHeight() == folded);
    for (int i = 0; i < 60; ++i) frame();
    CHECK (grid().getHeight() == height);
    CHECK (lane.getY() == top);
    motion::isReduced = true;
}

//==============================================================================
TEST_CASE ("a first look has a note in view and arrows to the others", "[ui][notes][roll][place]")
{
    Roll f ("a = track.add('Keys'); clip.add(a, at=1, len=1bar, notes='C2@1:1 C2@2:1 C6@3:1')");
    const auto isInView = [&] (int pitch) { const int y = f.at (0, pitch).y; return y > 0 && y < f.grid().getHeight(); };
    f.view->views().maximize (View::notes, false);
    f.view->setSize (1100, 700);
    f.view->perform (Action::zoomToFit);
    CHECK (isInView (36));
    CHECK_FALSE (isInView (84));

    std::vector<HiddenNotes*> arrows;
    for (auto* c : f.pane().getChildren()) if (auto* arrow = dynamic_cast<HiddenNotes*> (c); arrow != nullptr && arrow->isVisible()) arrows.push_back (arrow);
    REQUIRE (arrows.size() == 1);
    CHECK (arrows[0]->getTitle() == "1 note above");
    arrows[0]->onClick();
    CHECK (isInView (84));
}

TEST_CASE ("where a pattern is looked at first", "[ui][notes][roll][place]")
{
    PitchRows rows;
    const NoteList late { { .start = 9 * bar, .pitch = 72, .length = beat } }, none;
    NotesToShow s { rows, late };
    s.length = s.end = 4 * bar;
    s.bar = bar;
    s.width = 1000;
    s.height = 300;

    // All of it, if a sixteenth is then wide enough to hit.
    CHECK (placeFor (s).axis.toX (4 * bar) <= 1000.0);
    CHECK (placeFor (s).axis.origin == 0.0);

    // Otherwise its first notes, and with a time that bar at a quarter of the width.
    s.length = s.end = 64 * bar;
    const auto first = placeFor (s);
    CHECK (first.axis.origin == 9.0 * bar);
    CHECK (first.axis.pixels (beat / 4) >= 13.9);
    s.at = 20 * bar + beat;
    CHECK (std::abs (placeFor (s).axis.toX (20 * bar) - 250.0) < 1.0);

    // Without notes around those of the other tracks, and without any around the sound's root.
    NotesToShow empty { rows, none };
    empty.length = empty.end = empty.bar = bar;
    empty.width = 1000;
    empty.height = 300;
    empty.root = 36;
    const auto middle = [&] { return rows.pitchAt (juce::roundToInt (placeFor (empty).scrollY) + empty.height / 2); };
    CHECK (middle() == 36);
    const notation::ChannelNotes others { { 2, { { .start = 0, .pitch = 80 } } } };
    empty.others = &others;
    CHECK (middle() == 80);
}

TEST_CASE_METHOD (Roll, "a double-click on a bar of a clip shows that bar", "[ui][notes][roll][place]")
{
    REQUIRE (session.run ("p = pattern.add(t1, len=32bar, notes='C4@1:1'); clip.place(p, at=20)", {}));
    view->views().maximize (View::notes, false);
    auto& song = view->song().timeline();
    view->song().viewState().axis = { 800.0, 18.0 * bar };
    const juce::Point<int> place { juce::roundToInt (view->song().viewState().axis.toX (19 * bar + 25 * bar + beat)), 20 };
    song.mouseDown (event (song, place, place));
    song.mouseUp (event (song, place, place));
    song.mouseDoubleClick (event (song, place, place, left, 2));
    CHECK (pane().viewState().shown.length() == 32 * bar);
    const double x = state().axis.toX (25 * bar);
    CHECK (x >= 0.0);
    CHECK (x < grid().getWidth() * 0.5);
}

TEST_CASE_METHOD (Roll, "a quick press sounds long enough to be heard", "[ui][notes][roll][sound]")
{
    frame();
    const auto place = at (4 * beat + 200, 65);
    click (grid(), place);
    CHECK (grid().sound.isSounding());
    frame (HeldNote::shortest / 2);
    CHECK (grid().sound.isSounding());
    frame (HeldNote::shortest);
    CHECK_FALSE (grid().sound.isSounding());

    // As long as it is held, and not at all if that is switched off.
    grid().mouseDown (event (grid(), place, place));
    for (int i = 0; i < 5; ++i) frame (0.2);
    CHECK (grid().sound.isSounding());
    grid().mouseUp (event (grid(), place, place));
    CHECK_FALSE (grid().sound.isSounding());
    state().playsNotes = false;
    grid().mouseDown (event (grid(), place, place));
    CHECK_FALSE (grid().sound.isSounding());
    grid().mouseUp (event (grid(), place, place));
}
