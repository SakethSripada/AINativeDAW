#include "RollFixture.h"
#include "ui/support/NoteDrag.h"

using namespace daw;
using namespace daw::ui;
using namespace daw::test;

/** The piano roll where things meet: several events in a frame, others who write meanwhile, the ends of a clip, and
    notes that lie on or beside each other. */
namespace
{
constexpr const char* fourBars = "a = track.add('Keys'); clip.add(a, at=1, len=4bar, notes='C4@1:1 E4@2:1 G4@3:1 | - | - | -')";

struct Limits : Roll
{
    explicit Limits (const std::string& script = fourBars) : Roll (script) {}

    void down (juce::Point<int> p, int mods = left)                             { grid().mouseDown (event (grid(), p, p, mods)); }
    void moveTo (juce::Point<int> p, juce::Point<int> from, int mods = left)    { grid().mouseDrag (event (grid(), p, from, mods)); }
    void up (juce::Point<int> p, juce::Point<int> from, int mods = left)        { grid().mouseUp (event (grid(), p, from, mods)); }

    std::vector<int> pitches()
    {
        std::vector<int> list;
        for (auto& n : notes()) list.push_back (n.pitch);
        return list;
    }

    /** As it is on the screen, with what the grid has kept from before. */
    juce::Image picture()       { return pane().createComponentSnapshot (grid().getBounds()); }

    static int differences (const juce::Image& a, const juce::Image& b)
    {
        int count = 0;
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x) count += a.getPixelAt (x, y) != b.getPixelAt (x, y);
        return count;
    }
};
}

//==============================================================================
TEST_CASE_METHOD (Limits, "the eraser takes all that several events of one frame cross", "[ui][notes][roll][gesture]")
{
    const auto from = at (beat / 2, 58), to = at (beat / 2, 62);
    const int revision = session.revision();
    down (from, right);
    for (int i = 1; i <= 8; ++i) moveTo (from + (to - from) * i / 8, from, right);
    frame();
    CHECK (grid().timeline.current()->describe() == "1 deleted");
    up (to, from, right);
    CHECK (pitches() == std::vector { 64, 67 });
    CHECK (session.revision() == revision + 1);
}

TEST_CASE ("one right click deletes the note that can be seen, not the one below it", "[ui][notes][roll][gesture]")
{
    Limits f ("a = track.add('Keys'); clip.add(a, at=1, len=4bar, notes='C4@1:4 C4@2:1 | - | - | -')");
    const auto onShort = f.at (beat + beat / 2, 60);
    f.down (onShort, right);
    f.moveTo (onShort.translated (2, 1), onShort, right);        // a hand shakes
    f.up (onShort.translated (2, 1), onShort, right);
    REQUIRE (f.notes().size() == 1);
    CHECK (f.notes()[0].length == 4 * beat);

    // The way goes on to where the long one was to be seen.
    f.view->perform (Action::undo);
    REQUIRE (f.notes().size() == 2);
    f.drag (f.grid(), onShort, f.at (3 * beat, 60), right);
    CHECK (f.notes().empty());
}

//==============================================================================
TEST_CASE_METHOD (Limits, "a drag begins with the notes as they are then, not as they were at the press", "[ui][notes][roll][gesture]")
{
    const auto edge = at (beat, 60).translated (-3, 0), later = edge.translated (40, 0);
    down (edge);
    REQUIRE (session.run ("notes.set(pat1, 'C4@1:1 E4@2:1 G4@3:1 C5@4:1')", { .author = "agent" }));
    moveTo (later, edge);
    frame();
    up (later, edge);
    CHECK (pitches() == std::vector { 60, 64, 67, 72 });
    CHECK (notes()[0].length == 2 * beat);
    view->perform (Action::undo);
    CHECK (pitches() == std::vector { 60, 64, 67, 72 });

    // What was deleted under the hand doesn't come back.
    for (const auto place : { edge, at (beat / 2, 60) })
    {
        const int revision = session.revision();
        down (place);
        view->perform (Action::remove);
        moveTo (place.translated (40, 0), place);
        frame();
        up (place.translated (40, 0), place);
        CHECK (pitches() == std::vector { 64, 67, 72 });
        CHECK (session.revision() == revision + 1);         // the drag is no step
        view->perform (Action::undo);
    }
}

TEST_CASE_METHOD (Limits, "Esc gives back what the next note will be like", "[ui][notes][roll][gesture]")
{
    state().nextLength = beat;
    state().nextVelocity = 70;
    const auto begin = [&] (juce::Point<int> from, juce::Point<int> by, int mods)
    {
        down (from, mods);
        moveTo (from + by, from, mods);
        frame();
        REQUIRE (grid().cancelDrag());
        up (from + by, from, mods);
        CHECK (state().nextLength == beat);
        CHECK (state().nextVelocity == 70);
        CHECK (notes().size() == 3);
    };
    begin (at (6 * beat, 70), { 200, 0 }, left);
    begin (at (beat, 60).translated (-3, 0), { 80, 0 }, left);
    begin (at (beat / 2, 60), { 0, 30 }, leavesGrid);
}

TEST_CASE ("closing the window while a note is held gives it back and nothing else happens", "[ui][notes][roll][gesture]")
{
    auto f = std::make_unique<Limits>();
    const auto from = f->at (beat / 2, 60);
    f->down (from);
    f->moveTo (from.translated (40, 0), from);
    f->frame();
    REQUIRE (f->notes()[0].start == beat);
    f->view.reset();
    CHECK_FALSE (f->session.isInGesture());
}

//==============================================================================
TEST_CASE_METHOD (Limits, "a click on one of several selected notes leaves only that one selected", "[ui][notes][roll]")
{
    drag (grid(), at (4 * beat + 50, 70), at (6 * beat - 50, 70), shift);
    REQUIRE (notes().size() == 11);
    REQUIRE (selection().notes().size() == 8);
    const auto one = at (4 * beat + beat / 8, 70);
    click (grid(), one, shift);                             // the key that adds and copies keeps the others
    CHECK (selection().notes().size() == 8);
    click (grid(), one);
    CHECK (selection().notes() == std::vector { NoteKey { 1, 1, 4 * beat, 70 } });
    drag (grid(), one, one.translated (0, -2 * state().rows.height));
    CHECK (std::count_if (notes().begin(), notes().end(), [] (auto& n) { return n.pitch == 72; }) == 1);
    CHECK (std::count_if (notes().begin(), notes().end(), [] (auto& n) { return n.pitch == 70; }) == 7);

    // Held and moved without a click before, they go together.
    view->perform (Action::selectAll);
    drag (grid(), at (beat / 2, 60), at (beat / 2, 61));
    CHECK (pitches()[1] == 65);
}

//==============================================================================
TEST_CASE_METHOD (Limits, "the outline scrolls with the grid, stays at the pointer and leaves nothing behind", "[ui][notes][roll][paint]")
{
    view->state().hints.setLearned ("9 9 9 9 9");
    const auto place = at (6 * beat + beat / 8, 66);
    hover (place);
    picture();
    for (const float turn : { -0.3f, -0.3f, 0.2f })
    {
        const int top = state().top();
        grid().mouseWheelMove (event (grid(), place, place, 0), { 0.0f, turn, false, false, false });
        frame();
        CHECK (state().top() != top);
        CHECK (state().pointedPitch == grid().pitchAt ((float) place.y));
        const auto kept = picture();
        grid().repaint();
        CHECK (differences (kept, picture()) == 0);
    }
}

TEST_CASE_METHOD (Limits, "another tool shows at once what it would do", "[ui][notes][roll]")
{
    const auto place = at (6 * beat, 60);
    hover (place);
    REQUIRE (state().pointedPitch == 60);
    view->perform (Action::pointerTool);
    CHECK (state().pointedPitch == -1);
    CHECK (grid().getMouseCursor() == juce::MouseCursor (juce::MouseCursor::NormalCursor));
    view->perform (Action::drawTool);
    CHECK (state().pointedPitch == 60);

    grid().mouseExit (event (grid(), place, place, 0));
    view->perform (Action::paintTool);
    CHECK (state().pointedPitch == -1);

    // A note that goes away under the pointer leaves an empty place.
    view->perform (Action::drawTool);
    hover (at (beat / 2, 60));
    CHECK (state().pointedPitch == -1);
    selection().setNotes ({ { 1, 1, 0, 60 } });
    view->perform (Action::remove);
    CHECK (state().pointedPitch == 60);
}

//==============================================================================
TEST_CASE ("beside a note that is shorter than a step", "[ui][notes][roll]")
{
    Limits f ("a = track.add('Keys'); clip.add(a, at=1, len=4bar, notes='C4@1:.125v77 | - | - | -')");
    f.state().axis = { 12.0, 0.0 };
    const auto beside = f.at (beat / 4, 60).translated (-30, 0);
    REQUIRE_FALSE (f.grid().hitTest (beside.toFloat()));
    const auto before = f.notes()[0];

    SECTION ("a click adds one after it")
    {
        f.click (f.grid(), beside);
        REQUIRE (f.notes().size() == 2);
        CHECK (f.notes()[0] == before);
        CHECK (f.notes()[1].start == beat / 8);
    }

    SECTION ("painting leaves the step alone, and the outline says so")
    {
        f.view->perform (Action::paintTool);
        f.hover (beside);
        CHECK (f.state().pointedPitch == -1);
        const int revision = f.session.revision();
        f.down (beside);
        CHECK_FALSE (f.grid().sound.isSounding());
        const auto next = beside.translated (80, 0);
        f.moveTo (next, beside);
        f.up (next, beside);
        CHECK (f.session.revision() == revision + 1);
        REQUIRE (f.notes().size() == 2);                    // the way on is painted
        CHECK (f.notes()[1].start == beat / 4);
        CHECK (f.grid().sound.isSounding());
        f.hover (f.at (3 * beat / 4, 60));
        CHECK (f.state().pointedPitch == 60);
    }
}

TEST_CASE_METHOD (Roll, "a press on the pale copy of a note takes hold of it as it is", "[ui][notes][roll][extend]")
{
    REQUIRE (session.run ("notes.set(pat1, 'C4@1:1v77 E4@2:1 | -')", {}));
    const auto from = at (2 * bar + beat / 8, 60), to = from.translated (0, -2 * state().rows.height);
    grid().mouseDown (event (grid(), from, from));
    REQUIRE (notes().size() == 4);
    CHECK (notes()[2] == Note { .start = 2 * bar, .pitch = 60, .length = beat, .velocity = 77 });
    grid().mouseDrag (event (grid(), to, from));
    grid().mouseUp (event (grid(), to, from));
    REQUIRE (notes().size() == 4);
    CHECK (notes()[0].pitch == 60);
    CHECK (notes()[2].pitch == 62);
}

//==============================================================================
TEST_CASE_METHOD (Limits, "a note goes to the last step at most, and back in whole steps", "[ui][notes][roll][gesture]")
{
    const auto from = at (beat / 2, 60), to = at (17 * beat + beat / 2, 60);
    drag (grid(), from, to);
    CHECK (notes().back().start == 4 * bar - beat / 4);
    view->perform (Action::undo);

    selection().setNotes ({ { 1, 1, 0, 60 } });
    for (int i = 0; i < 70; ++i) view->perform (Action::nudgeRight);
    CHECK (notes().back().start == 4 * bar - beat / 4);
    for (int i = 0; i < 3; ++i) view->perform (Action::nudgeLeft);
    CHECK (notes().back().start == 4 * bar - beat);
}

TEST_CASE_METHOD (Limits, "the label says how far a note went, not how far it was pulled", "[ui][notes][roll][gesture]")
{
    const auto from = at (beat + beat / 2, 64);
    down (from);
    moveTo (from.translated (-200, 0), from);
    frame();
    CHECK (notes()[1].start == 0);
    CHECK (grid().timeline.current()->describe().containsIgnoreCase ("1 beat"));
    up (from.translated (-200, 0), from);
}

TEST_CASE ("folded to the key, a note stays under the pointer and lands in the key", "[ui][notes][roll][gesture]")
{
    Limits f ("song.key='Am'; a = track.add('Keys'); clip.add(a, at=1, len=4bar, notes='[G#4 C5]@1:1 A4@2:1 | - | - | -')");
    f.view->perform (Action::foldToScale);
    REQUIRE (f.state().rows.isShown (68));
    f.selection().setNotes ({ { 1, 1, 0, 68 }, { 1, 1, 0, 72 } });
    const auto from = f.at (beat / 2, 68);
    f.down (from);
    int last = 68;
    for (int i = 1; i <= 24; ++i)
    {
        const auto place = from.translated (0, -4 * i);
        f.moveTo (place, from);
        f.frame();
        CHECK (f.notes()[0].pitch == f.grid().pitchAt ((float) place.y));
        CHECK (f.notes()[0].pitch >= last);
        CHECK ((last = f.notes()[0].pitch) != 70);
        if (last != 68) CHECK (f.state().key->contains (f.notes()[1].pitch));      // the chord stays one of the key
    }
    CHECK (f.state().rows.isShown (68));
    f.up (from.translated (0, -96), from);
    f.frame();
    CHECK_FALSE (f.state().rows.isShown (68));              // nothing uses it any more
}

//==============================================================================
TEST_CASE ("zooming to fit shows all of a long pattern, and to the selection just that", "[ui][notes][roll][place]")
{
    Limits f ("a = track.add('Keys'); clip.add(a, at=1, len=16bar, notes='C4@1:1 | - | - | - | - | - | - | - | - | - | - | - | - | - | - | C5@1:1 E5@2:1')");
    f.state().grid = adaptiveGrid;
    const double width = f.grid().getWidth();
    const auto xOf = [&] (Ticks t) { return f.state().axis.toX (t); };
    f.view->perform (Action::zoomToFit);
    CHECK (xOf (0) == 0.0);
    CHECK (xOf (16 * bar) <= width);
    CHECK (xOf (16 * bar) > 0.9 * width);

    f.selection().setNotes ({ { 1, 1, 15 * bar, 72 }, { 1, 1, 15 * bar + beat, 76 } });
    f.view->perform (Action::zoomToSelection);
    CHECK (xOf (15 * bar) >= 0.0);
    CHECK (xOf (15 * bar) < 0.1 * width);
    CHECK (xOf (15 * bar + 2 * beat) <= width);
    CHECK (xOf (15 * bar + 2 * beat) > 0.9 * width);

    f.selection().setNotes ({});
    CHECK_FALSE (f.pane().canPerform (Action::zoomToSelection));

    REQUIRE (f.session.run ("p = pattern.add(t1, len=200bar, notes='C4@1:1'); clip.place(p, at=20)", {}));
    f.selection().setPattern (2);
    f.view->perform (Action::zoomToFit);
    CHECK (xOf (200 * bar) <= width);
}

TEST_CASE_METHOD (Limits, "a clip that ends before its pattern does shows so, and is made longer by writing there", "[ui][notes][roll][extend]")
{
    view->state().hints.setLearned ("9 9 9 9 9");
    const auto place = at (3 * bar + beat, 72);
    const auto whole = grid().createComponentSnapshot (grid().getLocalBounds());
    REQUIRE (session.run ("clip.trim(c1, end=3)", {}));
    const auto trimmed = grid().createComponentSnapshot (grid().getLocalBounds());
    CHECK (differences (whole, trimmed) > grid().getHeight() * 100);
    CHECK (whole.getPixelAt (place.x + 3, place.y + 3) != trimmed.getPixelAt (place.x + 3, place.y + 3));

    auto promised = grid().newNoteAt (at (2 * bar - beat, 72).toFloat(), {});
    REQUIRE (promised);
    CHECK_FALSE (promised->growth);
    promised = grid().newNoteAt (place.toFloat(), {});
    REQUIRE (promised);
    REQUIRE (promised->growth);
    CHECK (promised->growth->text == "Make the clip 4 bars long");
    const int revision = session.revision();
    click (grid(), place);
    CHECK (session.revision() == revision + 1);
    CHECK (notes().size() == 4);
    CHECK (pattern().length == 4 * bar);
    CHECK (view->state().scene.clip (1)->length == 4 * bar);
    view->perform (Action::undo);
    CHECK (notes().size() == 3);
    CHECK (view->state().scene.clip (1)->length == 2 * bar);

    // Where another clip plays that part, it is heard there.
    REQUIRE (session.run ("clip.place(pat1, at=9)", {}));
    selection().setClips ({ 1 });
    promised = grid().newNoteAt (place.toFloat(), {});
    REQUIRE (promised);
    CHECK_FALSE (promised->growth);
}
