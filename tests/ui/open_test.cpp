#include "Render.h"
#include "UiFixture.h"
#include "EngineFixture.h"
#include "base/Text.h"
#include "library/Catalog.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::render;
using daw::test::UiFixture;

/** Whatever is added or opened is found again: its track is selected and in view, its editor is open, and the first
    click there makes sound. */
namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

struct Opened : UiFixture
{
    explicit Opened (const std::string& script = {}) : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setVisible (true);
        view->setSize (1600, 1000);
        state().onProblem = [this] (juce::String text) { said = text; };
    }

    Workspace& state()                      { return view->state(); }
    const Scene& scene()                    { return state().scene; }
    const EditorTarget& target()            { return state().target(); }
    NotesView& roll()                       { return dynamic_cast<NotesView&> (*view->views().pane (View::notes)); }
    StepsCanvas& steps()                    { return dynamic_cast<StepsView&> (*view->views().pane (View::steps)).rows(); }

    /** As every way of adding does it. */
    void add (const juce::String& script)
    {
        const auto done = state().run ("Add", script);
        INFO (said);
        REQUIRE (done);
        state().openAdded (done->changes);
    }

    /** One click in the middle of a cell of the piano roll. */
    void clickRoll (Ticks at, int pitch)
    {
        auto& s = roll().viewState();
        click (roll().grid(), { juce::roundToInt (s.axis.toX (at)) + 3, s.rows.yOf (pitch) - s.top() + s.rows.height / 2 });
    }

    void clickStep (int row, int step)
    {
        StepLayout layout;
        layout.length = scene().pattern (target().pattern)->length;
        const auto place = juce::Point<int> (StepsCanvas::headerWidth + layout.xOf (step) + 4, row * steps().rowHeight() + steps().rowHeight() / 2);
        click (steps(), place);
    }

    /** The lowest pitch that the roll shows now, so that a click hits a key a bass can play. */
    int visiblePitch()
    {
        auto& s = roll().viewState();
        const int middle = roll().grid().getHeight() / 2;
        for (int pitch = 0; pitch < 128; ++pitch) if (s.rows.yOf (pitch) - s.top() <= middle) return pitch;
        return 60;
    }

    juce::String said;
};

float loudest (const Project& project)
{
    const auto audio = render (project);
    return audio.getMagnitude (0, audio.getNumSamples());
}
}

TEST_CASE ("one click after adding a bass to an empty project makes it sound", "[ui][open]")
{
    Opened f;
    f.add ("sound.add('Pure Sub')");
    CHECK (f.state().selection.track() == 1);
    REQUIRE (f.view->views().isInFront (View::notes));
    REQUIRE (f.target().added);
    CHECK (f.scene().clipList().empty());               // the clip isn't there before the first note

    f.clickRoll (0, f.visiblePitch());
    REQUIRE (f.scene().clipList().size() == 1);
    CHECK (loudest (f.session.project()) > 0.01f);
}

TEST_CASE ("one click after adding drums to an empty project makes them sound", "[ui][open]")
{
    Opened f;
    f.add ("sound.add('Clean Kick')");
    REQUIRE (f.view->views().isInFront (View::steps));
    f.clickStep (0, 0);
    REQUIRE (f.scene().clipList().size() == 1);
    CHECK (loudest (f.session.project()) > 0.01f);
}

TEST_CASE ("a file that is added is shown as what it is, and heard without a click", "[ui][open]")
{
    const juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 44100);
    Opened f;
    f.add ("track1 = track.add('Voice')\naudio.add(track1, " + toJuce (quoteText (file.getFile().getFullPathName().toStdString())) + ", at=1)");
    CHECK (f.view->views().isInFront (View::notes));
    CHECK (f.target().clip == f.scene().clipList().front().number);
    CHECK (loudest (f.session.project()) > 0.1f);
}

TEST_CASE ("a track that is added leaves no clip of another selected", "[ui][open]")
{
    Opened ui { "a = track.add('Keys')\ndevice.add(a, 'wavetable')\nclip.add(a, at=1, len=1bar, notes='C4: 1')\n" };
    ui.state().open ({ .track = 1, .clip = 1 });
    REQUIRE (ui.state().selection.clips().size() == 1);
    ui.add ("b = track.add('Bass')\ndevice.add(b, 'bass808')");
    CHECK (ui.state().selection.track() == 2);
    CHECK (ui.state().selection.clips().empty());
}

TEST_CASE ("undo after adding gives the exact state before", "[ui][open]")
{
    Opened f ("k = track.add('Keys'); device.add(k, 'wavetable'); clip.add(k, at=1, len=4bar, notes='C4@1')");
    const auto before = f.content();
    const auto shown = f.target();
    f.add ("sound.add('Glass Bell', after=t1)");
    REQUIRE (f.state().selection.track() == 2);

    f.state().undo();
    CHECK (f.content() == before);
    CHECK (f.state().selection.track() == 1);
    CHECK (f.target() == shown);

    f.state().redo();
    CHECK (f.state().selection.track() == 2);
}

TEST_CASE ("the row that was added between a hundred others is entirely in view", "[ui][open]")
{
    std::string script;
    for (int i = 0; i < 100; ++i) script += "track.add('Track " + std::to_string (i + 1) + "')\n";
    Opened f (script);

    for (int after : { 90, 5, 100 })
    {
        f.add ("sound.add('Glass Bell', after=t" + juce::String (after) + ")");
        for (int i = 0; i < 60; ++i) f.frame();
        const int added = f.state().selection.track();
        CHECK (added > 100);
        CHECK (f.target().track == added);

        auto& song = f.view->song();
        const auto* row = song.timeline().layout.rowOf (added);
        REQUIRE (row != nullptr);
        const double top = row->y - song.viewState().scrollY, bottom = row->bottom() - song.viewState().scrollY;
        INFO (after << ": " << top << " to " << bottom << " of " << song.timeline().getHeight());
        CHECK (top >= 0.0);
        CHECK (bottom <= song.timeline().getHeight());
    }
}

TEST_CASE ("a new clip is as long as a short song, and playing doesn't change what is shown", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable'); clip.add(a, at=1, len=4bar, notes='C4@1')\nb = track.add('B'); device.add(b, 'wavetable')");
    f.state().selectTrack (2);
    const auto shown = f.target();
    REQUIRE (shown.added);
    CHECK (shown.added->start == 0);
    CHECK (shown.added->length == 4 * bar);

    for (int second = 0; second < 60; ++second)
    {
        f.transport.setPosition ((second * 2 % 40) * beat);
        f.frame (1.0);
        CHECK (f.target() == shown);
    }
}

TEST_CASE ("undoing the first note gives the same new clip back", "[ui][open]")
{
    Opened f ("b = track.add('B'); device.add(b, 'wavetable')");
    f.state().open ({ .view = View::notes, .track = 1 });
    const auto shown = f.target();
    f.clickRoll (0, f.visiblePitch());
    REQUIRE_FALSE (f.target().added);

    // The playhead has moved on meanwhile, which would place another one.
    f.transport.setPosition (20 * bar);
    f.view->perform (Action::undo);
    CHECK (f.scene().clipList().empty());
    CHECK (f.target() == shown);

    f.view->perform (Action::redo);
    CHECK (f.scene().clipList().size() == 1);
    CHECK_FALSE (f.target().added);
}

TEST_CASE ("a first note that is let go of outside leaves nothing", "[ui][open]")
{
    Opened f ("b = track.add('B'); device.add(b, 'wavetable')");
    f.state().open ({ .view = View::notes, .track = 1 });
    const auto shown = f.target();
    auto& grid = f.roll().grid();
    f.drag (grid, { 40, grid.getHeight() / 2 }, { 200, grid.getHeight() / 2 }, juce::ModifierKeys::leftButtonModifier, false);
    CHECK_FALSE (f.target().added);
    f.view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (f.scene().clipList().empty());
    CHECK (f.target() == shown);
}

TEST_CASE ("notes selected in one clip are left alone when another is shown", "[ui][open]")
{
    // Two clips of one track have a note at the same place.
    Opened f ("k = track.add('Keys'); device.add(k, 'wavetable')\nclip.add(k, at=1, len=1bar, notes='C4@1')\nclip.add(k, at=2, len=1bar, notes='C4@1')");
    const auto& clips = f.scene().clipList();
    const auto first = clips[0], second = clips[1];
    f.state().open ({ .view = View::notes, .clip = first.number });
    f.state().selection.setNotes ({ { first.pattern, 1, 0, 60 } });

    f.state().open ({ .view = View::notes, .clip = second.number });
    f.view->perform (Action::remove);
    CHECK (f.scene().pattern (first.pattern)->notes.at (1).size() == 1);
}

TEST_CASE ("undo goes back to the track that the step was made on", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable'); clip.add(a, at=1, len=1bar, notes='C4@1')\nb = track.add('B')");
    f.state().open ({ .view = View::notes, .track = 1 });
    f.state().setProperty (trackRef (1), "vol", "-6");
    f.state().selectTrack (2);
    f.state().undo();
    CHECK (f.state().selection.track() == 1);
}

TEST_CASE ("each drum of a recorded kit has a row that plays it", "[ui][open][sampled]")
{
    const auto drums = library::Catalog::get().search ("", "drums");
    const auto kit = std::ranges::find (drums, library::SoundEntry::Type::kit, &library::SoundEntry::type);
    if (kit == drums.end()) SKIP ("no sound pack is installed");
    const auto names = library::Catalog::get().keyNames (kit->id);

    Opened f;
    f.add ("sound.add(" + toJuce (quoteText (kit->id)) + ")");
    REQUIRE (f.view->views().isInFront (View::steps));
    f.clickStep (0, 0);
    f.clickStep (1, 0);
    REQUIRE (f.scene().clipList().size() == 1);

    const auto& notes = f.scene().pattern (f.target().pattern)->notes.at (1);
    REQUIRE (notes.size() == 2);
    CHECK (notes[0].pitch == names.begin()->first);
    CHECK (notes[1].pitch == std::next (names.begin())->first);
    CHECK (loudest (f.session.project()) > 0.01f);

    f.clickStep (0, 0);                                 // the other drum stays
    CHECK (f.scene().pattern (f.target().pattern)->notes.at (1).size() == 1);
}

TEST_CASE ("a new clip fills a section, and ends before the next clip", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable'); clip.add(a, at=1, len=24bar, notes='C4@1')\nb = track.add('B'); device.add(b, 'wavetable'); clip.add(b, at=15, len=2bar, notes='C4@1')\n"
              "section.add('Verse', at=9); section.add('Hook', at=17)");
    f.transport.setPosition (10 * bar);
    f.state().selectTrack (2);
    CHECK_FALSE (f.target().added);                     // what is there comes first

    f.view->perform (Action::newPattern);
    REQUIRE (f.target().added);
    CHECK (f.target().added->start == 8 * bar);
    CHECK (f.target().added->end() == 14 * bar);
}

TEST_CASE ("a new clip follows the meter of the song", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable')");
    f.state().selectTrack (1);
    REQUIRE (f.target().added);
    CHECK (f.target().added->end() == 8 * bar);
    REQUIRE (f.session.run ("song.meter = '6/8'", {}));
    REQUIRE (f.target().added);
    CHECK (f.target().added->end() == 8 * 3 * beat);
}

TEST_CASE ("a double click on an empty track makes a clip there", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable')");
    f.state().selectTrack (1);
    auto& canvas = f.view->song().timeline();
    const auto* row = canvas.layout.rowOf (1);
    REQUIRE (row != nullptr);
    const juce::Point<int> at (juce::roundToInt (f.view->song().viewState().axis.toX (2 * bar + beat)), row->y + row->height / 2);
    canvas.mouseDoubleClick (f.event (canvas, at, at, juce::ModifierKeys::leftButtonModifier, 2));
    REQUIRE (f.scene().clipList().size() == 1);
    CHECK (f.scene().clipList().front().start == 2 * bar);
}

TEST_CASE ("a double click on bar 7 of a clip shows bar 7", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable'); clip.add(a, at=1, len=8bar, loop=8bar, notes='C4@1')");
    auto& canvas = f.view->song().timeline();
    const auto* row = canvas.layout.rowOf (1);
    REQUIRE (row != nullptr);
    const juce::Point<int> at (juce::roundToInt (f.view->song().viewState().axis.toX (6 * bar + beat)), row->y + row->height / 2);
    canvas.mouseDoubleClick (f.event (canvas, at, at, juce::ModifierKeys::leftButtonModifier, 2));
    for (int i = 0; i < 60; ++i) f.frame();

    CHECK (f.view->views().isInFront (View::notes));
    const double x = f.roll().viewState().axis.toX (6 * bar + beat);
    INFO (x);
    CHECK (x >= 0.0);
    CHECK (x < f.roll().grid().getWidth());
}

TEST_CASE ("duplicating what a clip plays puts the copy behind it, in one step", "[ui][open]")
{
    Opened f ("a = track.add('A'); device.add(a, 'wavetable'); clip.add(a, at=1, len=2bar, notes='C4@1')");
    const auto revision = f.session.revision();
    f.view->perform (Action::duplicatePattern);
    CHECK (f.session.revision() == revision + 1);
    REQUIRE (f.scene().clipList().size() == 2);
    CHECK (f.scene().clipList()[1].start == 2 * bar);
    CHECK (f.scene().clipList()[1].pattern != f.scene().clipList()[0].pattern);
    CHECK (f.target().clip == f.scene().clipList()[1].number);
}

TEST_CASE_METHOD (Opened, "what is added far down and far along comes into view both ways", "[ui][open]")
{
    const juce::ScopedValueSetter<bool> moving (motion::isReduced, false);
    const auto settle = [] { for (int i = 0; i < 90; ++i) frame(); };
    juce::String tracks;
    for (int i = 0; i < 30; ++i) tracks << "track.add('T" << i << "')\n";
    REQUIRE (state().run ("Tracks", tracks));
    settle();
    add ("k = track.add('Last'); device.add(k, 'wavetable'); clip.add(k, at=200, len=2bar, notes='C4@1:4')");
    settle();

    auto& song = view->song();
    const auto* row = song.timeline().layout.rowOf (31);
    REQUIRE (row != nullptr);
    CHECK (row->y >= song.viewState().top());
    CHECK (row->bottom() <= song.viewState().top() + song.timeline().getHeight());
    CHECK (song.viewState().axis.toX (199 * bar) >= 0.0);
    CHECK (song.viewState().axis.toX (199 * bar) < song.timeline().getWidth());
}
