#include "PaintMarks.h"
#include "UiFixture.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;
constexpr int left = juce::ModifierKeys::leftButtonModifier, ctrl = juce::ModifierKeys::commandModifier | juce::ModifierKeys::ctrlModifier;

/** Lets things move for as long as a test lasts. */
struct Moving
{
    Moving()        { motion::isReduced = false; }
    ~Moving()       { motion::isReduced = true; }
};

/** A canvas of 1000 by 400 with nothing on it. */
struct Bare
{
    juce::Component canvas;
    TimeAxis axis { 100.0, 0.0 };
    double y = 0.0, now = 0.0;
    int timesMoved = 0;
    Timeline timeline { canvas, axis, y, 2.0, 10000.0 };

    Bare()
    {
        motion::isReduced = true;
        canvas.setSize (1000, 400);
        timeline.view.maxY = 5000.0;
        timeline.onMoved = [this] { ++timesMoved; };
    }

    void run (double seconds, double rate = 60.0)       { for (int i = 0; i < juce::roundToInt (seconds * rate); ++i) timeline.frame (now += 1.0 / rate); }
    void wheel (juce::Point<int> at, float dx, float dy, bool isSmooth, int mods = 0)
    {
        timeline.wheel (test::UiFixture::event (canvas, at, at, mods), { dx, dy, false, isSmooth, false });
    }
};

/** Counts what it is told. */
struct Counting final : CanvasDrag
{
    struct Counts { int moves = 0, passes = 0, finished = 0; double lastX = 0.0; };
    explicit Counting (Counts& c) : counts (c) {}
    void move (const juce::MouseEvent& e) override      { ++counts.moves; counts.lastX = e.position.x; }
    void pass (const juce::MouseEvent&) override        { ++counts.passes; }
    void finish() override                              { ++counts.finished; }
    Counts& counts;
};

struct Keys : test::UiFixture
{
    Keys() : UiFixture (R"(a = track.add('Keys')
b = track.add('Bass')
p = pattern.add(a, len=4bar, notes='C4@1:4 E4@2:4 G4@3:4')
clip.place(p, at=1, len=4bar)
clip.add(b, at=1, len=2bar, notes='C2@1:4'))")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->editors().show (Editor::notes);
        view->editors().setMaximized (true);
    }

    NotesView& pane()                       { return dynamic_cast<NotesView&> (*view->editors().currentPane()); }
    NotesState& state()                     { return pane().viewState(); }
    NotesCanvas& grid()                     { return pane().grid(); }
    const NoteList& notes()                 { return view->state().scene.pattern (1)->notes.at (1); }
    juce::Point<int> at (Ticks t, int pitch)    { return { juce::roundToInt (state().axis.toX (t)), state().rows.yOf (pitch) - state().top() + state().rows.height / 2 }; }
};
}

TEST_CASE ("a glide arrives in its time without going past, at any frame rate", "[ui][motion]")
{
    const Moving moving;

    for (const double rate : { 30.0, 60.0, 120.0 })
    {
        motion::Glide glide (10.0);
        glide.to (110.0, 0.12);
        double before = 10.0;
        int frames = 0;

        while (glide.step (1.0 / rate, 0.01) && frames < 1000)
        {
            CHECK (glide.value() >= before);
            CHECK (glide.value() <= 110.0);
            before = glide.value();
            if (++frames == juce::roundToInt (0.12 * rate)) CHECK (glide.value() > 108.0);
        }

        CHECK (glide.value() == 110.0);
        CHECK (frames < rate * 0.4);
    }
}

TEST_CASE ("with reduced motion places change at once and colors still fade", "[ui][motion]")
{
    motion::Glide place, light;
    motion::apply (motion::Setting::reduced);
    place.to (5.0, motion::time::travel);
    light.fadeTo (1.0, motion::time::hoverOut);
    CHECK (place.value() == 5.0);
    CHECK_FALSE (place.isMoving());
    CHECK (light.isMoving());
    motion::apply (motion::Setting::full);
    CHECK_FALSE (motion::isReduced);
    motion::isReduced = true;
}

TEST_CASE ("the time under the pointer stays there in every frame of a zoom", "[ui][motion]")
{
    Bare bare;
    const Moving moving;
    bare.timeline.view.set (500000.0, 100.0, 0.0);
    const double held = bare.axis.origin + 640.0 * bare.axis.ticksPerPixel;
    const double scale = bare.axis.ticksPerPixel;
    int frames = 0;

    for (int notch = 0; notch < 3; ++notch)
    {
        bare.wheel ({ 640, 100 }, 0.0f, 0.3f, false, ctrl);
        for (int i = 0; i < 4; ++i, ++frames)
        {
            bare.run (1.0 / 60.0);
            CHECK (std::abs ((held - bare.axis.origin) / bare.axis.ticksPerPixel - 640.0) < 0.01);
        }
    }

    bare.run (1.0);
    CHECK (std::abs ((held - bare.axis.origin) / bare.axis.ticksPerPixel - 640.0) < 0.01);
    CHECK (bare.axis.ticksPerPixel == Approx (scale / std::pow (2.0, 3 * 0.3 * 1.6)).epsilon (1.0e-6));

    const int moves = bare.timesMoved;
    bare.run (1.0);
    CHECK (bare.timesMoved == moves);
}

TEST_CASE ("a hundred small steps on a touchpad scroll as far as they say", "[ui][timeline]")
{
    Bare bare;
    const Moving moving;
    constexpr float point = 1.0f / 512.0f;          // as JUCE passes it on
    for (int i = 0; i < 100; ++i) bare.wheel ({ 100, 100 }, 0.0f, -point, true);
    CHECK (bare.y == Approx (100.0).margin (0.001));
    for (int i = 0; i < 100; ++i) bare.wheel ({ 100, 100 }, -0.25f * point, 0.0f, true);
    CHECK (bare.axis.origin == Approx (25.0 * bare.axis.ticksPerPixel).margin (0.01));
}

TEST_CASE ("the first notch of a wheel zooms as far as any other", "[ui][timeline]")
{
    // A new song is shown at the usual scale, which nobody has set.
    TimeAxis axis;
    double y = 0.0;
    ViewMotion view { axis, y, 2.0, 10000.0 };
    const double before = axis.ticksPerPixel;
    view.zoomAround (300.0, 1.25, true);
    CHECK (axis.ticksPerPixel == Approx (before / 1.25));
}

TEST_CASE ("a pinch zooms around its middle", "[ui][timeline]")
{
    Bare bare;
    bare.timeline.view.set (100000.0, 100.0, 0.0);
    bare.timeline.magnify (test::UiFixture::event (bare.canvas, { 300, 10 }, { 300, 10 }, 0), 2.0f);
    CHECK (bare.axis.ticksPerPixel == Approx (50.0));
    CHECK (bare.axis.origin + 300.0 * 50.0 == Approx (130000.0));
}

TEST_CASE ("a drag held past the edge scrolls as far however many events the mouse sends", "[ui][timeline]")
{
    const auto scrolled = [] (int eventsPerSecond)
    {
        Bare bare;
        Counting::Counts counts;
        bare.timeline.press (std::make_unique<Counting> (counts), test::UiFixture::event (bare.canvas, { 500, 200 }, { 500, 200 }));
        const auto held = test::UiFixture::event (bare.canvas, { 1040, 440 }, { 500, 200 });
        bare.timeline.drag (held);

        for (int i = 0; i < 100; ++i)               // a second of frames
        {
            for (int n = eventsPerSecond * i / 100; n < eventsPerSecond * (i + 1) / 100; ++n) bare.timeline.drag (held);
            bare.run (0.01, 100.0);
        }

        CHECK (counts.moves <= 102);
        return std::pair (bare.axis.origin / bare.axis.ticksPerPixel, bare.y);
    };

    const auto few = scrolled (10), many = scrolled (1000);
    CHECK (few.first > 300.0);
    CHECK (few.second > 300.0);
    CHECK (few.first == Approx (many.first));
    CHECK (few.second == Approx (many.second));
}

TEST_CASE ("a drag that begins at the edge doesn't scroll until it has left it", "[ui][timeline]")
{
    Bare bare;
    Counting::Counts counts;
    bare.timeline.view.set (100000.0, 100.0, 1000.0);
    bare.timeline.press (std::make_unique<Counting> (counts), test::UiFixture::event (bare.canvas, { 5, 200 }, { 5, 200 }));
    bare.timeline.drag (test::UiFixture::event (bare.canvas, { 12, 200 }, { 5, 200 }));
    bare.run (0.5);
    CHECK (bare.axis.origin == 100000.0);

    bare.timeline.drag (test::UiFixture::event (bare.canvas, { 200, 200 }, { 5, 200 }));
    bare.run (0.1);
    bare.timeline.drag (test::UiFixture::event (bare.canvas, { 12, 200 }, { 5, 200 }));
    bare.run (0.5);
    CHECK (bare.axis.origin < 100000.0);
}

TEST_CASE ("a drag is carried out once a frame and ends where it was released", "[ui][timeline]")
{
    Bare bare;
    Counting::Counts counts;
    const auto at = [&] (int x) { return test::UiFixture::event (bare.canvas, { x, 200 }, { 500, 200 }); };
    bare.timeline.press (std::make_unique<Counting> (counts), at (500));
    CHECK (counts.moves == 1);
    for (int i = 0; i < 20; ++i) bare.timeline.drag (at (500 + i));
    CHECK (counts.moves == 1);
    CHECK (counts.passes == 20);
    bare.run (0.1);
    CHECK (counts.moves == 2);
    CHECK (counts.lastX == 519.0);

    bare.timeline.drag (at (530));
    bare.timeline.release (at (531));
    CHECK (counts.lastX == 531.0);
    CHECK (counts.finished == 1);
}

TEST_CASE ("the page turns with the playhead until the user looks elsewhere", "[ui][timeline]")
{
    Bare bare;
    bare.timeline.follow (500.0, true);
    CHECK (bare.axis.origin == 0.0);
    bare.timeline.follow (998.0, true);
    CHECK (bare.axis.origin == Approx (898.0 * 100.0));         // it lands at a tenth of the width

    bare.wheel ({ 10, 10 }, 0.0f, -0.1f, false);
    const double place = bare.axis.origin;
    bare.timeline.follow (1200.0, true);
    CHECK (bare.axis.origin == place);

    bare.timeline.follow (1200.0, false);
    bare.timeline.follow (1200.0, true);                        // played again
    CHECK (bare.axis.origin > place);
}

TEST_CASE ("the grid is as fine as can be aimed at", "[ui][timeline]")
{
    const auto at = [] (double pixelsPerBeat) { return gridAt (adaptiveGrid, { (double) beat / pixelsPerBeat, 0.0 }, bar, beat / 4); };
    CHECK (at (400.0) == beat / 4);
    CHECK (at (48.0) == beat / 4);
    CHECK (at (47.0) == beat / 2);
    CHECK (at (12.0) == beat);
    CHECK (at (6.0) == 2 * beat);
    CHECK (at (3.0) == bar);
    CHECK (at (2.9) == 2 * bar);
    CHECK (gridAt (beat, { 1.0, 0.0 }, bar, beat / 4) == beat);
    CHECK (gridAt (0, { 1.0, 0.0 }, bar, beat / 4) == 0);
}

TEST_CASE ("one window moves the clock at a time, and another takes over when it stops", "[ui][motion]")
{
    struct Client final : FrameClock::Client { int frames = 0; void frame (double) override { ++frames; } } client;
    juce::Component a, b;
    FrameClock::Window first (a), second (b);
    auto& clock = first.frames();
    REQUIRE (&clock == &second.frames());
    clock.add (client);

    for (int i = 0; i < 10; ++i) { clock.refreshed (first, 5000.0 + i * 0.016); clock.refreshed (second, 5000.004 + i * 0.016); }
    CHECK (client.frames == 10);

    for (int i = 0; i < 20; ++i) clock.refreshed (second, 5000.2 + i * 0.016);
    CHECK (client.frames >= 25);
    clock.remove (client);
}

//==============================================================================
TEST_CASE_METHOD (Keys, "editing notes never moves the piano roll", "[ui][notes][timeline]")
{
    for (const double offset : { 0.0, 0.5, 3.0, 7.25, 12.0 })
    {
        const double place = 300.0 + offset;
        state().axis = { 48.0, 1000.0 };
        state().scrollY = place;
        const auto axis = state().axis;
        const auto isSame = [&] { return state().scrollY == place && state().axis == axis; };

        setNotes (view->state(), 1, "Add", { { 1, { { 0, 60, beat, 100, false }, { beat, 75, beat, 100, false } } } });
        CHECK (isSame());
        view->state().selection.setNotes ({ NoteKey { 1, 1, beat, 75 } });
        view->perform (Action::nudgeUp);
        CHECK (isSame());
        view->perform (Action::remove);
        CHECK (isSame());
        view->perform (Action::undo);
        CHECK (isSame());
        REQUIRE (session.run ("t1.vol = -3", {}));
        const auto renamed = session.run ("pat1.name = 'Other'", {});
        INFO ((renamed ? "" : renamed.error().message));
        REQUIRE (renamed);
        CHECK (isSame());
    }
}

TEST_CASE_METHOD (Keys, "folding keeps the row in the middle to the pixel", "[ui][notes][timeline]")
{
    REQUIRE (session.run ("song.key = 'C major'", {}));
    state().scrollY = state().rows.yOf (60) + 5.0 - grid().getHeight() / 2.0;
    view->perform (Action::foldToScale);
    CHECK (state().scrollY == state().rows.yOf (60) + 5.0 - grid().getHeight() / 2.0);
}

TEST_CASE_METHOD (Keys, "each pattern is shown where it was left", "[ui][notes][timeline]")
{
    state().axis = { 30.0, 9000.0 };
    state().scrollY = 250.0;
    view->state().selectTrack (2);
    CHECK (state().axis.origin == 0.0);
    view->state().selectTrack (1);
    CHECK (state().axis == TimeAxis { 30.0, 9000.0 });
    CHECK (state().scrollY == 250.0);
}

TEST_CASE_METHOD (Keys, "a hand that shakes doesn't change the length of a new note", "[ui][notes][timeline]")
{
    state().axis = { 48.0, 0.0 };
    state().grid = beat / 4;
    state().nextLength = beat;
    drag (grid(), at (6 * beat, 67).translated (15, 0), at (6 * beat, 67).translated (22, 0), left);
    REQUIRE (notes().size() == 3);                      // the pointer selects, it doesn't draw
    view->state().setTool (Tool::draw);
    drag (grid(), at (6 * beat, 67).translated (15, 0), at (6 * beat, 67).translated (22, 0), left);
    REQUIRE (notes().size() == 4);
    CHECK (notes().back().length == beat);

    // From its own end: a step to the right makes it a step longer, wherever it was pressed.
    drag (grid(), at (8 * beat, 67).translated (2, 0), at (8 * beat, 67).translated (22, 0), left);
    REQUIRE (notes().size() == 5);
    CHECK (notes().back().length == beat + beat / 4);
}

TEST_CASE_METHOD (Keys, "hovering marks only the notes that change", "[ui][notes][timeline]")
{
    state().axis = { 192.0, 0.0 };      // each note is 80 pixels long
    state().scrollY = state().rows.yOf (72);
    pane().resized();
    grid().mouseMove (event (grid(), at (beat / 2, 60), at (beat / 2, 60), 0));
    test::PaintMarks marks (*view);
    grid().mouseMove (event (grid(), at (beat / 2, 60).translated (3, 0), at (beat / 2, 60), 0));
    CHECK (marks.isEmpty());
    grid().mouseMove (event (grid(), at (beat + beat / 2, 64), at (beat / 2, 60), 0));
    const auto area = marks.take().getBounds();
    CHECK (area.getWidth() < 240);
    CHECK (area.getHeight() < 120);
    CHECK_FALSE (area.isEmpty());
}

TEST_CASE_METHOD (Keys, "what is kept while scrolling is what would be painted anew", "[ui][timeline]")
{
    const auto look = [&] (juce::Component& c)
    {
        juce::Image image (juce::Image::ARGB, 2 * c.getWidth(), 2 * c.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        REQUIRE (c.getCachedComponentImage() != nullptr);
        c.getCachedComponentImage()->paint (g);
        return image;
    };
    const auto isSame = [] (const juce::Image& a, const juce::Image& b)
    {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) { UNSCOPED_INFO ("at " << x << ", " << y); return false; }
        return true;
    };

    REQUIRE (session.run ("clip.place(pat1, at=7, len=9bar); clip.add(t2, at=4, len=3bar, notes='C2@1 D2@2.5')", {}));
    view->editors().setMaximized (false);
    view->song().viewState().axis = { 173.0, 0.0 };
    state().axis = { 37.0, 0.0 };

    for (auto* canvas : { (juce::Component*) &view->song().timeline(), (juce::Component*) &grid() })
    {
        for (const auto by : { juce::Point<float> (0.0f, 0.0f), { -33.0f, 0.0f }, { -7.4f, 0.0f }, { -180.7f, 0.0f }, { 61.3f, -9.0f }, { 0.0f, 5.0f }, { -5000.0f, 0.0f }, { 4000.0f, 0.0f } })
        {
            canvas->mouseWheelMove (event (*canvas, { 100, 50 }, { 100, 50 }, 0), { by.x / 512.0f, by.y / 512.0f, false, true, false });
            const auto kept = look (*canvas);
            canvas->repaint();
            INFO (canvas->getTitle() << " after " << by.toString());
            CHECK (isSame (kept, look (*canvas)));
        }
    }

    // What changes the content without scrolling shows as well.
    const auto shows = [&] (const char* what, const std::function<void()>& change)
    {
        look (grid());
        change();
        const auto kept = look (grid());
        grid().repaint();
        INFO (what);
        CHECK (isSame (kept, look (grid())));
    };
    shows ("higher rows", [&] { grid().mouseWheelMove (event (grid(), { 200, 100 }, { 200, 100 }, juce::ModifierKeys::commandModifier | juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier), { 0.0f, 0.5f, false, false, false }); });
    shows ("a key", [&] { REQUIRE (session.setProperty ({ Kind::song, 0 }, "key", "D minor")); });
    shows ("a color", [&] { REQUIRE (session.setProperty ({ Kind::track, 1 }, "color", "#ff4040")); });
}

TEST_CASE_METHOD (Keys, "nothing is painted a second after things have moved", "[ui][timeline]")
{
    const Moving moving;
    view->perform (Action::zoomIn);
    grid().mouseWheelMove (event (grid(), { 200, 200 }, { 200, 200 }, 0), { 0.0f, -0.3f, false, false, false });
    view->song().timeline().mouseWheelMove (event (view->song().timeline(), { 200, 20 }, { 200, 20 }, ctrl), { 0.0f, 0.3f, false, false, false });
    for (int i = 0; i < 60; ++i) frame();
    test::PaintMarks marks (*view);
    for (int i = 0; i < 60; ++i) frame();
    CHECK (marks.isEmpty());
}

TEST_CASE_METHOD (Keys, "the upper half of the ruler sets the loop and the lower half takes the playhead", "[ui][timeline]")
{
    view->editors().setMaximized (false);
    view->song().viewState().axis = { 96.0, 0.0 };
    view->song().viewState().grid = bar;
    auto& ruler = *find<TimeRuler> (view->song());
    const auto on = [] (Ticks t, int y) { return juce::Point<int> ((int) (t / 96), y); };

    drag (ruler, on (bar, 5).translated (4, 0), on (3 * bar, 5).translated (-6, 0));
    CHECK (transport.loopRange().start == bar);
    CHECK (transport.loopRange().end == 3 * bar);
    CHECK (transport.position() == 0);

    drag (ruler, on (bar, 22), on (2 * bar, 22), left, false);
    CHECK (transport.position() == 2 * bar);
    ruler.mouseUp (event (ruler, on (2 * bar, 22), on (bar, 22)));
    CHECK (transport.loopRange().end == 3 * bar);

    // Less than six pixels in the upper half is a click that shook.
    drag (ruler, on (beat, 5), on (beat, 5).translated (5, 0));
    CHECK (transport.position() == beat);
    CHECK (transport.loopRange().start == bar);

    // Escape sets back what was looped before, and how.
    transport.setLoopMode (LoopMode::song);
    drag (ruler, on (4 * bar, 5), on (6 * bar, 5), left, false);
    CHECK (transport.loopMode() == LoopMode::range);
    view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (transport.loopMode() == LoopMode::song);
    CHECK (transport.chosenRange().end == 3 * bar);
}

TEST_CASE_METHOD (Keys, "a clip sticks to the edges of others where the grid has no line", "[ui][arrangement][timeline]")
{
    view->editors().setMaximized (false);
    REQUIRE (session.run ("clip.add(t2, at=6.3, len=1bar, notes='C2@1')", {}));
    auto& song = view->song();
    song.viewState().axis = { 96.0, 0.0 };
    song.viewState().grid = bar;
    song.refresh();
    const auto& clips = view->state().scene.clipList();
    const auto edge = clips.back().start;
    REQUIRE (edge % bar != 0);

    const auto* row = song.timeline().layout.rowOf (1);
    const juce::Point<int> from (100, row->y + row->height / 2), to (from.x + juce::roundToInt ((double) edge / 96.0) + 3, from.y);
    drag (song.timeline(), from, to);
    CHECK (view->state().scene.clip (1)->start == edge);
}

TEST_CASE_METHOD (Keys, "a selected note belongs to its pattern", "[ui][notes][selection]")
{
    // Both clips of the track have a C4 at their start.
    REQUIRE (session.run ("clip.add(t1, at=6, len=1bar, notes='C4@1 E4@2')", {}));
    auto& workspace = view->state();
    const auto notesOf = [&] (int pattern) { return workspace.scene.pattern (pattern)->notes.at (1).size(); };
    const auto other = workspace.scene.clipList().back().pattern;
    REQUIRE (other != 1);
    REQUIRE (workspace.selection.pattern() == 1);

    grid().mouseDown (event (grid(), at (beat / 2, 60), at (beat / 2, 60)));
    grid().mouseUp (event (grid(), at (beat / 2, 60), at (beat / 2, 60)));
    REQUIRE (workspace.selection.hasNote ({ 1, 1, 0, 60 }));
    CHECK_FALSE (workspace.selection.hasNote ({ other, 1, 0, 60 }));

    // The editor of the other pattern has nothing selected, so there is nothing to delete.
    const auto before = std::pair (notesOf (1), notesOf (other));
    workspace.selection.setPattern (other);
    workspace.selection.setNotes ({ { 1, 1, 0, 60 } });
    const auto kept = workspace.selection.notes();
    CHECK (workspace.selection.notesIn (other, 1).empty());
    view->perform (Action::remove);
    CHECK (std::pair (notesOf (1), notesOf (other)) == before);
    CHECK (workspace.selection.notes() == kept);
}
