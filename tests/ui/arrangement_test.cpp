#include "EngineFixture.h"
#include "UiFixture.h"
#include "commands/SongCommands.h"
#include "model/ClipTakes.h"
#include "ui/support/TimeText.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

/** A group of two tracks with one pattern, and a track on its own. */
struct Song : UiFixture
{
    Song() : UiFixture (R"(a = track.add('Kick')
b = track.add('Hat')
g = track.group('Beat', [a, b])
l = track.add('Lead')
p = pattern.add(g, len=1bar, notes='Kick: 1 3')
clip.place(p, at=1, len=2bar)
clip.place(p, at=5, len=2bar)
clip.add(l, at=2, len=1bar, notes='C4@1:4'))")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        state().axis = { 96.0, 0.0 };       // a beat is 40 pixels
        state().grid = bar;
        view->song().refresh();
    }

    ArrangementState& state()               { return view->song().viewState(); }
    ArrangementCanvas& canvas()             { return view->song().timeline(); }
    const Scene& scene()                    { return view->state().scene; }
    ui::Selection& selection()              { return view->state().selection; }

    juce::Point<int> at (Ticks t, int track)
    {
        const auto* row = canvas().layout.rowOf (track);
        REQUIRE (row != nullptr);
        return { juce::roundToInt (state().axis.toX (t)), row->y + row->height / 2 - state().top() };
    }

    static constexpr int alt = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier;
    static constexpr int shift = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier;
    static constexpr int ctrl = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier;
    static constexpr int kick = 1, hat = 2, group = 3, lead = 4;
};
}

TEST_CASE_METHOD (Song, "rows follow the track list and folding", "[ui][arrangement]")
{
    auto& layout = canvas().layout;
    REQUIRE (layout.rows().size() == 4);
    CHECK (layout.rows()[0].track == group);
    CHECK (layout.rows()[0].height == ArrangementState::groupHeight);
    CHECK (layout.blocks (0).size() == 2);
    CHECK (layout.blocks (1).size() == 2);                  // the kick's part of the group's pattern
    CHECK (layout.blocks (1)[0].type == ArrangementLayout::Block::Type::lane);

    state().folded.insert (group);
    view->song().refresh();
    CHECK (layout.rows().size() == 2);
    CHECK (layout.rowOf (kick) == nullptr);
    CHECK (layout.rowAt (layout.totalHeight()) == nullptr);
    CHECK (layout.rowAt (layout.totalHeight() - 1)->track == lead);
}

TEST_CASE_METHOD (Song, "a point finds the clip and its edges", "[ui][arrangement]")
{
    auto& layout = canvas().layout;
    const auto hit = [&] (int x, int track) { return layout.hitTest (at (0, track).withX (x), state().axis); };
    CHECK (hit (100, group).block->clip == 1);
    CHECK (hit (100, group).zone == ArrangementLayout::Zone::body);
    CHECK (hit (2, group).zone == ArrangementLayout::Zone::start);
    CHECK (hit (318, group).zone == ArrangementLayout::Zone::end);
    CHECK_FALSE (hit (320, group));
    CHECK (hit (170, lead).block->clip == 3);
    CHECK (layout.clipsIn ({ 0, 0, 200, layout.totalHeight() }, state().axis) == std::vector { 1, 3 });
}

TEST_CASE_METHOD (Song, "dragging a clip moves it by the grid as one step", "[ui][arrangement][gesture]")
{
    const auto revision = session.revision();
    drag (canvas(), at (beat, group), at (beat, group).translated (170, 0));
    CHECK (scene().clip (1)->start == bar);
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (scene().clip (1)->start == 0);

    drag (canvas(), at (beat, group), at (beat, group).translated (50, 0), alt);
    CHECK (scene().clip (1)->start == 50 * 96);
}

TEST_CASE_METHOD (Song, "a click selects and changes nothing", "[ui][arrangement]")
{
    const auto revision = session.revision();
    click (canvas(), at (bar + beat, lead));
    CHECK (selection().clips() == std::vector { 3 });
    CHECK (selection().track() == lead);
    click (canvas(), at (beat, group), ctrl);
    CHECK (selection().clips() == std::vector { 1, 3 });
    click (canvas(), at (10 * bar / 4, lead));
    CHECK (selection().clips().empty());
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (Song, "Shift drags a copy and selects it", "[ui][arrangement][gesture]")
{
    drag (canvas(), at (bar + beat, lead), at (3 * bar + beat, lead), shift);
    REQUIRE (scene().clipList().size() == 4);
    CHECK (scene().clip (3)->start == bar);
    REQUIRE (selection().clips().size() == 1);
    CHECK (scene().clip (selection().clips()[0])->start == 3 * bar);
    CHECK (scene().clip (selection().clips()[0])->pattern == scene().clip (3)->pattern);
}

TEST_CASE_METHOD (Song, "edges trim and keep the notes in place", "[ui][arrangement][gesture]")
{
    state().grid = beat;
    const auto edge = at (0, group).translated (2, 0);
    drag (canvas(), edge, edge.translated (80, 0));
    CHECK (scene().clip (1)->start == 2 * beat);
    CHECK (scene().clip (1)->offset == 2 * beat);
    CHECK (scene().clip (1)->end() == 2 * bar);

    const auto end = at (2 * bar, group).translated (-2, 0);
    drag (canvas(), end, end.translated (-1000, 0));
    CHECK (scene().clip (1)->length == beat);
}

TEST_CASE_METHOD (Song, "Escape takes a drag back", "[ui][arrangement][gesture]")
{
    drag (canvas(), at (beat, group), at (3 * bar, group), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (scene().clip (1)->start != 0);
    CHECK (session.isInGesture());
    CHECK (view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (scene().clip (1)->start == 0);
    CHECK_FALSE (session.isInGesture());
    CHECK_FALSE (session.stepsSince (0).size() > 1);
}

TEST_CASE_METHOD (Song, "tools draw, slice, mute and erase", "[ui][arrangement][gesture]")
{
    view->perform (Action::drawTool);
    drag (canvas(), at (4 * bar + 10, lead), at (6 * bar - 10, lead));
    REQUIRE (scene().clipList().size() == 4);
    const int drawn = selection().clips().at (0);
    CHECK (scene().clip (drawn)->start == 4 * bar);
    CHECK (scene().clip (drawn)->length == 2 * bar);

    // The pattern just drawn is current now, so the next click places it again.
    click (canvas(), at (8 * bar + 10, lead));
    CHECK (scene().clip (selection().clips().at (0))->pattern == scene().clip (drawn)->pattern);

    click (canvas(), at (8 * bar + 10, lead), juce::ModifierKeys::rightButtonModifier);
    CHECK (scene().clipList().size() == 4);

    view->perform (Action::sliceTool);
    click (canvas(), at (5 * bar, lead));
    CHECK (scene().clipList().size() == 5);
    CHECK (scene().clip (drawn)->length == bar);

    view->perform (Action::muteTool);
    click (canvas(), at (4 * bar + 100, lead));
    CHECK (scene().clip (drawn)->mute);
}

TEST_CASE_METHOD (Song, "a double click adds a clip once", "[ui][arrangement]")
{
    const auto spot = at (5 * bar + 10, lead);
    click (canvas(), spot);
    canvas().mouseDown (event (canvas(), spot, spot, juce::ModifierKeys::leftButtonModifier, 2));
    canvas().mouseDoubleClick (event (canvas(), spot, spot, juce::ModifierKeys::leftButtonModifier, 2));
    canvas().mouseUp (event (canvas(), spot, spot, juce::ModifierKeys::leftButtonModifier, 2));
    CHECK (scene().clipList().size() == 4);
    CHECK (scene().clip (selection().clips().at (0))->start == 5 * bar);
}

TEST_CASE_METHOD (Song, "copy, paste, duplicate and delete", "[ui][arrangement]")
{
    auto& song = view->song();
    selection().setClips ({ 1, 3 });
    song.performAction (Action::copy);
    transport.setPosition (9 * bar);
    song.performAction (Action::paste);
    REQUIRE (selection().clips().size() == 2);
    CHECK (scene().clip (selection().clips()[0])->start == 9 * bar);
    CHECK (scene().clip (selection().clips()[1])->start == 10 * bar);

    song.performAction (Action::duplicate);
    CHECK (scene().clip (selection().clips()[0])->start == 11 * bar);
    song.performAction (Action::remove);
    CHECK (scene().clipList().size() == 5);
    CHECK (selection().clips().empty());
}

TEST_CASE_METHOD (Song, "the scene agrees with a fresh one after every kind of edit", "[ui][scene]")
{
    const auto check = [&]
    {
        const Scene fresh (session.project());
        REQUIRE (fresh.trackList().size() == scene().trackList().size());
        REQUIRE (fresh.clipList().size() == scene().clipList().size());
        REQUIRE (fresh.patternList().size() == scene().patternList().size());
        for (std::size_t i = 0; i < fresh.trackList().size(); ++i)
        {
            auto &a = fresh.trackList()[i], &b = scene().trackList()[i];
            CHECK (std::tie (a.number, a.parent, a.depth, a.children, a.mute, a.solo, a.isSilenced, a.name, a.color, a.volume, a.pan)
                    == std::tie (b.number, b.parent, b.depth, b.children, b.mute, b.solo, b.isSilenced, b.name, b.color, b.volume, b.pan));
        }
        for (std::size_t i = 0; i < fresh.clipList().size(); ++i)
        {
            auto &a = fresh.clipList()[i], &b = scene().clipList()[i];
            CHECK (std::tie (a.number, a.pattern, a.owner, a.start, a.length, a.offset, a.mute) == std::tie (b.number, b.pattern, b.owner, b.start, b.length, b.offset, b.mute));
        }
        for (auto& p : fresh.patternList())
        {
            const auto* other = scene().pattern (p.number);
            REQUIRE (other != nullptr);
            CHECK (std::tie (p.owner, p.uses, p.length, p.name, p.channels, p.notes) == std::tie (other->owner, other->uses, other->length, other->name, other->channels, other->notes));
        }
    };

    for (auto* line : { "t1.vol = -7", "t2.solo = on", "t2.solo = off", "t4.name = 'Synth'", "t3.color = '#112233'", "c1.start = 3", "c2.mute = on",
                        "clip.unique(c2)", "clip.split(c1, at=4)", "notes.set(pat1, 'Hat: 1 2 3 4')", "pat1.len = 2bar", "track.move(t4, in=t3)",
                        "track.copy(t3)", "clip.delete(c1)", "track.delete(t2)", "pattern.delete(pat2)", "song.meter = '3/4'" })
    {
        INFO (line);
        REQUIRE (session.run (line, {}));
        check();
    }

    while (session.canUndo())
    {
        REQUIRE (session.undo());
        check();
    }
}

TEST_CASE_METHOD (Song, "swiping over mute buttons is one step", "[ui][tracks][gesture]")
{
    auto& list = view->song().trackList();
    const int x = list.getWidth() - 45;
    const auto y = [&] (int track) { return canvas().layout.rowOf (track)->y + 14; };
    const auto revision = session.revision();
    drag (list, { x, y (kick) }, { x, y (lead) });
    CHECK (scene().track (kick)->mute);
    CHECK (scene().track (hat)->mute);
    CHECK (scene().track (lead)->mute);
    CHECK (session.revision() == revision + 1);
}

TEST_CASE_METHOD (Song, "dragging a header reorders and regroups", "[ui][tracks]")
{
    auto& list = view->song().trackList();
    const auto* leadRow = canvas().layout.rowOf (lead);
    const auto* kickRow = canvas().layout.rowOf (kick);
    drag (list, { 60, leadRow->y + 12 }, { 60, kickRow->y + kickRow->height - 6 });
    CHECK (scene().track (lead)->parent == group);
    CHECK (scene().trackList()[2].number == lead);
}

namespace
{
/** Verse over bars 1 to 4 and Hook over bars 5 and 6, on top of the song. */
struct Sectioned : Song
{
    Sectioned()
    {
        REQUIRE (session.run ("section.add('Verse', at=1); section.add('Hook', at=5)", {}));
        view->song().refresh();
    }

    SectionStrip& strip()                   { return view->song().sectionStrip(); }
    juce::Point<int> on (Ticks t)           { return { juce::roundToInt (state().axis.toX (t)), 10 }; }

    std::string order() const
    {
        std::string text;
        for (auto& s : view->state().scene.sectionList()) text += s.name.toStdString() + " " + std::to_string (s.start / bar + 1) + ".." + std::to_string (s.end / bar + 1) + " ";
        return text;
    }
};
}

TEST_CASE_METHOD (Song, "sections take no room until there are any", "[ui][arrangement][sections]")
{
    CHECK (view->song().sectionStrip().getHeight() == 0);
    REQUIRE (session.run ("section.add('Hook', at=5)", {}));
    CHECK (view->song().sectionStrip().getHeight() == SectionStrip::height);
    REQUIRE (session.undo());
    CHECK (view->song().sectionStrip().getHeight() == 0);

    transport.setPosition (4 * bar + beat);
    view->perform (Action::newSection);
    REQUIRE (scene().sectionList().size() == 1);
    CHECK (scene().sectionList().front().start == 4 * bar);
}

TEST_CASE_METHOD (Sectioned, "dragging a section takes its clips along", "[ui][arrangement][sections]")
{
    CHECK (order() == "Verse 1..5 Hook 5..7 ");
    const auto revision = session.revision();
    drag (strip(), on (5 * bar), on (beat));
    CHECK (order() == "Hook 1..3 Verse 3..5 ");         // the last section ends with its last clip
    CHECK (scene().clip (2)->start == 0);
    CHECK (scene().clip (1)->start == 2 * bar);
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (order() == "Verse 1..5 Hook 5..7 ");

    drag (strip(), on (5 * bar), on (beat), shift);
    CHECK (order() == "Hook 1..3 Verse 3..7 Hook 7..9 ");
    CHECK (scene().clipList().size() == 4);
}

TEST_CASE_METHOD (Sectioned, "dragging a section's edge leaves the clips alone", "[ui][arrangement][sections]")
{
    drag (strip(), on (4 * bar).translated (2, 0), on (3 * bar).translated (2, 0));
    CHECK (order() == "Verse 1..4 Hook 4..7 ");
    CHECK (scene().clip (2)->start == 4 * bar);
}

TEST_CASE_METHOD (Sectioned, "clicking a section selects its bars, and Escape gives a drag up", "[ui][arrangement][sections]")
{
    click (strip(), on (5 * bar));
    CHECK (selection().range() == TimeRange { 4 * bar, 6 * bar });
    CHECK (transport.loopMode() == LoopMode::song);         // L would loop them

    drag (strip(), on (5 * bar), on (beat), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (view->song().stepBack());
    strip().mouseUp (event (strip(), on (beat), on (5 * bar)));
    CHECK (order() == "Verse 1..5 Hook 5..7 ");
}

//==============================================================================
namespace
{
/** 4/4 at 120, 90 from bar 3 on, 3/4 from bar 5 on. */
struct TimedSong : Song
{
    TimedSong()     { REQUIRE (session.run ("song.tempo = 120; tempo.set(at=3, bpm=90); meter.set(at=5, meter='3/4')", {})); }

    SongTimeStrip& strip()                  { return view->song().songTimeStrip(); }
    juce::Point<int> on (Ticks t)           { return { juce::roundToInt (state().axis.toX (t)) + 6, 10 }; }
    std::string times() const               { return commands::describeSongTime (session.project(), true); }
};
}

TEST_CASE_METHOD (Song, "tempo changes take no room until there are any", "[ui][arrangement][tempo]")
{
    CHECK (view->song().songTimeStrip().getHeight() == 0);
    REQUIRE (session.run ("tempo.set(at=5, bpm=90)", {}));
    CHECK (view->song().songTimeStrip().getHeight() == SongTimeStrip::height);
    REQUIRE (session.undo());
    CHECK (view->song().songTimeStrip().getHeight() == 0);
}

TEST_CASE_METHOD (TimedSong, "tempo and meter changes are moved by dragging", "[ui][arrangement][tempo]")
{
    state().grid = bar;
    const auto revision = session.revision();
    drag (strip(), on (2 * bar), on (3 * bar));
    CHECK (times() == "tempo: 1=120 4=90 | meter: 1=4/4 5=3/4");
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());

    drag (strip(), on (4 * bar), on (5 * bar));
    CHECK (times() == "tempo: 1=120 3=90 | meter: 1=4/4 6=3/4");
    REQUIRE (session.undo());

    drag (strip(), on (2 * bar), on (2 * bar).translated (0, -15));
    CHECK (times() == "tempo: 1=120 3=105 | meter: 1=4/4 5=3/4");
    drag (strip(), on (0), on (0).translated (0, 20));
    CHECK (times() == "tempo: 1=100 3=105 | meter: 1=4/4 5=3/4");
    drag (strip(), on (0), on (2 * bar));           // the first can't leave the start
    CHECK (times() == "tempo: 1=100 3=105 | meter: 1=4/4 5=3/4");

    drag (strip(), on (2 * bar), on (3 * bar), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (view->song().stepBack());
    strip().mouseUp (event (strip(), on (3 * bar), on (2 * bar)));
    CHECK (times() == "tempo: 1=100 3=105 | meter: 1=4/4 5=3/4");
}

TEST_CASE_METHOD (TimedSong, "a tempo mark without room for its text is left out", "[ui][arrangement][tempo]")
{
    REQUIRE (session.run ("tempo.set(at=7, bpm=66); tempo.set(at=7.1.5, bpm=77)", {}));
    const auto at = scene().bars().startOf (7);
    const auto textAt = [&] (Ticks t) { return strip().hintAt (on (t), {}).subject; };
    CHECK (textAt (at) == "Tempo 66 bpm");
    CHECK_FALSE (textAt (at + beat / 2) == "Tempo 77 bpm");

    state().axis.ticksPerPixel /= 16;
    CHECK (textAt (at) == "Tempo 66 bpm");
    CHECK (textAt (at + beat / 2) == "Tempo 77 bpm");
}

TEST_CASE_METHOD (TimedSong, "a glide survives moving its ends", "[ui][arrangement][tempo]")
{
    state().grid = bar;
    REQUIRE (session.run ("tempo.set(at=3, bpm=140, over=2bar)", {}));
    CHECK (times() == "tempo: 1=120 3=90 3..5=140 | meter: 1=4/4 5=3/4");
    drag (strip(), on (2 * bar), on (bar));
    CHECK (times() == "tempo: 1=120 2=90 2..5=140 | meter: 1=4/4 5=3/4");
}

TEST_CASE_METHOD (TimedSong, "the grid and new clips follow the meter", "[ui][arrangement][tempo]")
{
    CHECK (barText (scene(), 4 * bar + 3 * beat) == "6");
    CHECK (scene().bars().snap (4 * bar + 4 * beat, bar) == 4 * bar + 3 * beat);
    REQUIRE (session.run ("clip.add(t1, at=6, notes='1')", {}));
    CHECK (scene().clipList().back().start == 4 * bar + 3 * beat);
    CHECK (scene().clipList().back().length == 3 * beat);
    CHECK (scene().barIn (scene().clipList().back().pattern) == 3 * beat);
}

TEST_CASE_METHOD (Song, "a clip says which take it plays, and its arrows go through them", "[ui][arrangement][takes]")
{
    // As a recording that keeps its passes leaves it.
    REQUIRE (session.run ("p = pattern.add(Lead, len=1bar, notes='E4@1:4'); q = pattern.add(Lead, len=1bar, notes='G4@1:4'); c3.len = 4bar", {}));
    const auto shown = [&]() -> const ClipItem& { return *scene().clip (3); };
    REQUIRE (session.apply ("Takes", "user", [&] (commands::Transaction& t) -> Status { takes::setPatterns (t.project, clips::find (t.project, 3), { shown().pattern, 3, 4 }); t.changed ({ Kind::clip, 3 }, "take"); return Ok {}; }));
    REQUIRE (session.setProperty ({ Kind::clip, 3 }, "take", "2"));
    CHECK (shown().take.count == 3);
    CHECK (shown().pattern == 3);

    const auto* row = canvas().layout.rowOf (lead);
    const auto& block = canvas().layout.blocks (canvas().layout.indexOf (*row)).front();
    const auto control = ArrangementLayout::takeControl (block, state().axis);
    REQUIRE (control);
    const auto on = [&] (double x) { return juce::Point<int> ((int) x, row->y + 6 - state().scrollY); };
    click (canvas(), on (control->second - 5));
    CHECK (shown().take.chosen == 3);
    click (canvas(), on (control->second - 5));
    CHECK (shown().take.chosen == 1);
    click (canvas(), on (control->first + 5));
    CHECK (shown().take.chosen == 3);
    CHECK (shown().start == 4 * beat);
}

TEST_CASE_METHOD (Song, "the arrows of the takes stay where they are while a short take plays", "[ui][arrangement][takes]")
{
    // Three recordings of bars 9 to 13, of which the second was stopped after a beat.
    const juce::TemporaryFile sound (".wav");
    test::writeConstant (sound.getFile(), 0.5f, 44100 * 8);
    REQUIRE (session.run ("song.tempo = 120; audio.add(Lead, '" + sound.getFile().getFullPathName().toStdString() + "', at=9)", {}));
    const int clip = scene().clipList().back().number;
    const auto audio = [&] { return clips::find (session.project(), clip).audio; };
    REQUIRE (session.apply ("Takes", "user", [&] (commands::Transaction& t) -> Status
    {
        auto takes = takes::all (*audio());
        takes.push_back (takes.front());
        takes.push_back (takes.front());
        takes[1].place.length = beat;
        takes[1].place.lastSecond = 0.5;
        takes::set (t.project, *audio(), takes, 1);
        t.changed ({ Kind::clip, clip }, "take");
        return Ok {};
    }));

    const auto* row = canvas().layout.rowOf (lead);
    const auto control = [&]
    {
        for (auto& b : canvas().layout.blocks (canvas().layout.indexOf (*canvas().layout.rowOf (lead)))) if (b.clip == clip) return ArrangementLayout::takeControl (b, state().axis);
        return std::optional<std::pair<double, double>>();
    };
    const auto place = control();
    REQUIRE (place);
    const int y = row->y + 6 - state().top();
    const auto shown = [&]() -> const ClipItem& { return *scene().clip (clip); };

    for (const int next : { 2, 3, 1, 2 })
    {
        click (canvas(), { (int) place->second - 5, y });
        CHECK (shown().take.chosen == next);
        CHECK (control() == place);
        CHECK (shown().length == (next == 2 ? beat : 4 * bar));
    }

    // Beside the short clip it can be seen as well as clicked.
    const auto picture = canvas().createComponentSnapshot (canvas().getLocalBounds(), true, 1.0f);
    CHECK (picture.getPixelAt ((int) place->second - 20, y - 3) != color::canvas);
    click (canvas(), { (int) place->first + 5, y });
    CHECK (shown().take.chosen == 1);
}
