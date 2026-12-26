#include "PaintMarks.h"
#include "SongFixture.h"
#include "commands/ClipCommands.h"
#include "engine/Export.h"
#include "model/Clips.h"
#include "ui/arrangement/Blade.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::test::song;

namespace
{
/** One track with a loop of a bar, eight bars long. */
struct Loop : test::UiFixture
{
    Loop() : UiFixture ("k = track.add('Kick'); clip.add(k, at=1, len=8bar, notes='1 3')")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        state().axis = { 96.0, 0.0 };
        view->song().refresh();
    }

    ArrangementState& state()       { return view->song().viewState(); }
    ArrangementCanvas& canvas()     { return view->song().timeline(); }
    const Scene& scene()            { return view->state().scene; }
    ui::Selection& selection()      { return view->state().selection; }
    juce::Point<int> at (Ticks t)   { return { state().axis.pixelAt (t), canvas().layout.rows()[0].y + 25 }; }
    void hover (juce::Point<int> p, int mods = 0)   { canvas().mouseMove (event (canvas(), p, p, mods)); }

    /** When the track plays a note, in beats of the whole song. */
    std::vector<Ticks> hits() const
    {
        std::vector<Ticks> found;
        for (auto& n : patterns::writtenNotesOn (*dynamic_cast<te::AudioTrack*> (session.project().track (1)))) found.push_back (n.start / beat);
        return found;
    }

    /** Adds a hit on the second beat of the bar that is worked on, as the step editor does. */
    void addHit (Ticks inPattern)
    {
        auto notes = scene().pattern (selection().pattern())->notes.at (1);
        notes.push_back ({ .start = inPattern, .pitch = 60, .length = beat / 4 });
        setNotes (view->state(), selection().pattern(), "Add note", { { 1, notes } });
    }
};

std::vector<Ticks> everyBar (std::vector<Ticks> also)
{
    for (Ticks b = 0; b < 8; ++b) { also.push_back (4 * b); also.push_back (4 * b + 2); }
    std::sort (also.begin(), also.end());
    return also;
}

/** How a component looks now. */
juce::Image look (juce::Component& c)
{
    juce::Image image (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
    juce::Graphics g (image);
    c.paintEntireComponent (g, false);
    return image;
}

bool isSame (const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) { UNSCOPED_INFO ("at " << x << ", " << y); return false; }
    return true;
}
}

//==============================================================================
TEST_CASE ("the blade takes the closest line inside a clip", "[ui][blade]")
{
    const notation::BarMap bars;
    CHECK (blade::placeIn (0, 4 * bar, bar + 100, bar, bars) == bar);
    CHECK (blade::placeIn (0, 4 * bar, 100, bar, bars) == bar);                             // the grid says 0, the clip's own edge
    CHECK (blade::placeIn (0, 4 * bar, 4 * bar - 100, bar, bars) == 3 * bar);
    CHECK (blade::placeIn (beat, 3 * beat, 2 * beat + 50, bar, bars) == 2 * beat + 50);     // no line inside
    CHECK (blade::placeIn (beat, 3 * beat, beat, bar, bars) == beat + blade::shortest);
    CHECK (blade::placeIn (0, 4 * bar, 777, 0, bars) == 777);                               // no grid
    CHECK_FALSE (blade::placeIn (0, blade::shortest, 10, 0, bars));
}

TEST_CASE_METHOD (Loop, "at every zoom the cut lies on the line that was shown", "[ui][blade]")
{
    view->perform (Action::sliceTool);
    const int kinds[] { 0, juce::ModifierKeys::altModifier };

    for (const double zoom : { 5.0, 23.7, 96.0, 311.3, 1000.0, 4999.0 })
        for (const int mods : kinds)
            for (const double part : { 0.001, 0.13, 0.5, 0.77, 0.999 })
            {
                state().axis = { zoom, std::max (0.0, part * 8.0 * bar - 300.0 * zoom) };
                view->song().refresh();
                const auto p = juce::Point<int> ((int) state().axis.toX ((Ticks) (part * 8.0 * bar)), at (0).y);
                hover (p, mods);
                INFO (zoom << " ticks a pixel, " << part << " of the way, " << mods);
                REQUIRE (canvas().bladeLine());
                const auto shown = canvas().bladeLine()->at;
                CHECK (shown > 0);
                CHECK (shown < 8 * bar);

                click (canvas(), p, mods | juce::ModifierKeys::leftButtonModifier);
                REQUIRE (scene().clipList().size() == 2);
                CHECK (scene().clipList()[0].end() == shown);
                CHECK (scene().clipList()[1].start == shown);
                REQUIRE (session.undo());
            }
}

TEST_CASE_METHOD (Loop, "cutting the last bar and adding a hit changes no other bar", "[ui][blade]")
{
    state().grid = bar;

    SECTION ("with the blade")
    {
        view->perform (Action::sliceTool);
        const auto revision = session.revision();
        click (canvas(), at (7 * bar + beat));
        CHECK (session.revision() == revision + 1);
    }

    SECTION ("with the key")
    {
        transport.setPosition (7 * bar);
        view->perform (Action::split);
    }

    SECTION ("from the menu")
    {
        view->state().selection.selectClip (1, 1, 1);
        ClipActions (view->state(), state()).makeBarDifferent (1, 7 * bar + beat);
    }

    REQUIRE (scene().clipList().size() == 2);
    REQUIRE (selection().clips() == std::vector { scene().clipList()[1].number });
    CHECK (hits() == everyBar ({}));
    addHit (beat);
    CHECK (hits() == everyBar ({ 7 * 4 + 1 }));
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (scene().clipList().size() == 1);
    CHECK (scene().patternList().size() == 1);
}

TEST_CASE_METHOD (Loop, "one bar in the middle becomes different and the others stay linked", "[ui][blade]")
{
    const auto revision = session.revision();
    ClipActions (view->state(), state()).makeBarDifferent (1, 3 * bar + beat);
    CHECK (session.revision() == revision + 1);
    REQUIRE (scene().clipList().size() == 3);
    CHECK (scene().clipList()[1].start == 3 * bar);
    CHECK (scene().clipList()[1].length == bar);
    CHECK (scene().clipList()[0].pattern == scene().clipList()[2].pattern);
    CHECK (scene().clipList()[0].pattern != scene().clipList()[1].pattern);
    addHit (beat);
    CHECK (hits() == everyBar ({ 3 * 4 + 1 }));
}

TEST_CASE_METHOD (Song, "the blade cuts what it is dragged across, and with Shift every track", "[ui][blade][gesture]")
{
    REQUIRE (session.run ("clip.add(t4, at=1, len=1bar, notes='C4@1'); c1.len = 1bar", {}));
    state().grid = beat;
    view->perform (Action::sliceTool);
    const auto revision = session.revision();
    const auto from = at (2 * beat, group);

    drag (canvas(), from, { from.x, at (0, lead).y });
    CHECK (scene().clipList().size() == 6);
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());

    click (canvas(), from, shift);
    CHECK (scene().clipList().size() == 6);
    REQUIRE (session.undo());

    click (canvas(), from);
    CHECK (scene().clipList().size() == 5);
    CHECK (scene().clip (selection().clips().at (0))->start == 2 * beat);       // the piece under the pointer
    REQUIRE (session.undo());

    // Escape while it is held takes the cut back.
    drag (canvas(), from, from.translated (0, 10), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (scene().clipList().size() == 5);
    view->song().stepBack();
    CHECK (scene().clipList().size() == 4);
    CHECK_FALSE (canvas().bladeLine());
}

TEST_CASE_METHOD (Loop, "the blade says why it doesn't cut", "[ui][blade]")
{
    juce::String said;
    view->state().onProblem = [&] (juce::String text) { said = text; };
    REQUIRE (session.run ("c1.len = 1/64", {}));
    state().axis = { 5.0, 0.0 };
    view->song().refresh();
    view->perform (Action::sliceTool);
    const auto revision = session.revision();
    click (canvas(), at (30));
    CHECK (said.contains ("too short"));
    CHECK (session.revision() == revision);
}

//==============================================================================
TEST_CASE_METHOD (Song, "a clip dropped over another one trims it, live and in one step", "[ui][arrangement][overlap]")
{
    REQUIRE (session.run ("clip.add(t4, at=4, len=4bar, notes='C4@1:4')", {}));
    const auto over = at (bar + beat, lead);
    const auto revision = session.revision();

    drag (canvas(), over, over.translated (4 * 160, 0), juce::ModifierKeys::leftButtonModifier, false);       // onto its third bar
    REQUIRE (scene().clip (3)->start == 5 * bar);
    REQUIRE (scene().clipList().size() == 5);                                   // the rest of it goes on behind
    CHECK (scene().clip (4)->end() == 5 * bar);
    canvas().mouseUp (event (canvas(), over.translated (4 * 160, 0), over));
    CHECK (session.revision() == revision + 1);
    CHECK (scene().clip (5)->start == 6 * bar);
    CHECK (scene().clip (5)->end() == 7 * bar);
    REQUIRE (session.undo());
    CHECK (scene().clip (4)->length == 4 * bar);

    state().cutsBelow = false;
    drag (canvas(), over, over.translated (4 * 160, 0));
    CHECK (scene().clip (4)->length == 4 * bar);
    CHECK (scene().clipList().size() == 4);
}

TEST_CASE_METHOD (Song, "clips that overlap share the height of their row and can both be reached", "[ui][arrangement][overlap]")
{
    REQUIRE (session.run ("clip.add(t4, at=2, len=2bar, notes='C4@1:4'); clip.add(t4, at=5, len=1bar, notes='C4@1:4')", {}));
    auto& layout = canvas().layout;
    const auto* row = layout.rowOf (lead);
    const auto& blocks = layout.blocks (layout.indexOf (*row));
    REQUIRE (blocks.size() == 3);
    CHECK (blocks[0].slots == 2.0f);
    CHECK (blocks[1].slots == 2.0f);
    CHECK (blocks[0].slot != blocks[1].slot);
    CHECK (blocks[2].slots == 1.0f);

    const auto upper = ArrangementLayout::heightsOf (*row, blocks[0]), lower = ArrangementLayout::heightsOf (*row, blocks[1]);
    CHECK (upper.second < lower.first);
    const int x = at (bar + beat, lead).x;
    CHECK (layout.hitTest ({ x, upper.first + 2 }, state().axis).block->clip == blocks[0].clip);
    CHECK (layout.hitTest ({ x, lower.first + 2 }, state().axis).block->clip == blocks[1].clip);
}

//==============================================================================
namespace
{
/** Lets things move for as long as a test lasts. */
struct Moving
{
    Moving()        { motion::isReduced = false; }
    ~Moving()       { motion::isReduced = true; }
};
}

TEST_CASE_METHOD (Song, "a clip goes to its new place and only the two places are painted", "[ui][arrangement][motion]")
{
    const Moving moving;
    canvas().timeline.view.stop();
    frame();
    test::PaintMarks marks (*view);
    REQUIRE (session.run ("c3.start = 3", {}));

    const auto* row = canvas().layout.rowOf (lead);
    const auto song = view->getLocalArea (&canvas(), canvas().getLocalBounds());
    const auto top = song.getY() + row->y;
    int frames = 0;
    bool wasBetween = false;

    for (; frames < 60; ++frames)
    {
        frame();
        const auto area = marks.take();
        if (area.isEmpty() && frames > 0) break;

        for (auto& part : area)
            if (part.intersects (song))
            {
                CHECK (part.getY() >= top - 2);
                CHECK (part.getBottom() <= top + row->height + 2);
                CHECK (part.getWidth() <= 2 * 160 + 8);
                wasBetween = true;
            }
    }

    CHECK (wasBetween);
    CHECK (frames > 8);         // 220 ms
    CHECK (frames < 40);
    for (int i = 0; i < 10; ++i) frame();
    CHECK (marks.isEmpty());    // nothing at rest
}

TEST_CASE_METHOD (Song, "after any motion the picture is what would be painted anew", "[ui][arrangement][motion]")
{
    const Moving moving;

    for (const char* line : { "c3.start = 4", "clip.trim(c1, end=2)", "clip.delete(c2)", "x = clip.split(c1, at=1.3); clip.unique(x)", "clip.add(t4, at=6, notes='C4@1')", "clip.copy(c3, to=4.3)" })
    {
        look (canvas());
        REQUIRE (session.run (line, {}));
        for (int i = 0; i < 40; ++i) { frame(); if (i % 3 == 0) look (canvas()); }
        const auto kept = look (canvas());
        canvas().repaint();
        INFO (line);
        CHECK (isSame (kept, look (canvas())));
    }

    while (session.canUndo())
    {
        REQUIRE (session.undo());
        for (int i = 0; i < 40; ++i) frame();
        const auto kept = look (canvas());
        canvas().repaint();
        CHECK (isSame (kept, look (canvas())));
    }
}

TEST_CASE_METHOD (Song, "a cut leaves both pieces where they are", "[ui][arrangement][motion]")
{
    const Moving moving;
    frame();
    look (canvas());
    REQUIRE (session.run ("clip.split(c1, at=2)", {}));
    const auto atOnce = look (canvas());
    for (int i = 0; i < 40; ++i) frame();
    CHECK (isSame (atOnce, look (canvas())));
}

//==============================================================================
TEST_CASE_METHOD (Song, "the draw tool places what its outline showed, and paints more of the same", "[ui][arrangement][draw]")
{
    view->perform (Action::drawTool);
    const auto hover = [&] (juce::Point<int> p) { canvas().mouseMove (event (canvas(), p, p, 0)); };
    selection().clear();

    hover (at (4 * bar + 30, lead));
    REQUIRE (canvas().outline());
    CHECK (canvas().outline()->source == 0);
    CHECK (canvas().outline()->start == 4 * bar);
    CHECK (canvas().outline()->length == bar);

    const auto revision = session.revision();
    drag (canvas(), at (4 * bar + 30, lead), at (7 * bar - beat, lead));
    CHECK (session.revision() == revision + 1);
    for (auto& c : scene().clipList()) UNSCOPED_INFO (c.number << " on " << c.owner << ": " << c.start << " to " << c.end());
    REQUIRE (scene().clipList().size() == 6);
    const auto* last = scene().clip (selection().clips().at (0));
    CHECK (last->start == 6 * bar);
    CHECK (scene().pattern (last->pattern)->uses == 3);

    // Now the selected one is placed again, linked.
    hover (at (9 * bar + 30, lead));
    REQUIRE (canvas().outline());
    CHECK (canvas().outline()->source == last->number);
    const int pattern = last->pattern;
    click (canvas(), at (9 * bar + 30, lead));
    CHECK (scene().clip (selection().clips().at (0))->start == 9 * bar);
    CHECK (scene().pattern (pattern)->uses == 4);

    // Not on another track, where its notes don't belong.
    hover (at (9 * bar + 30, kick));
    CHECK (canvas().outline()->source == 0);
    CHECK (canvas().outline()->track == kick);
    canvas().mouseExit (event (canvas(), {}, {}, 0));
    CHECK_FALSE (canvas().outline());
}

TEST_CASE_METHOD (Song, "a new clip fills only the room between others", "[ui][arrangement][draw]")
{
    REQUIRE (session.run ("clip.add(t4, at=6.3, len=1bar, notes='C4@1')", {}));
    view->perform (Action::drawTool);
    selection().clear();
    drag (canvas(), at (4 * bar + 30, lead), at (7 * bar + 3 * beat, lead));
    std::vector<std::pair<Ticks, Ticks>> placed;
    for (auto& c : scene().clipList()) if (c.owner == lead && c.start >= 4 * bar) placed.push_back ({ c.start / beat, c.end() / beat });
    CHECK (placed == std::vector<std::pair<Ticks, Ticks>> { { 16, 20 }, { 20, 22 }, { 22, 26 }, { 26, 28 }, { 28, 32 } });
}

TEST_CASE_METHOD (Loop, "the first change of a linked clip can be kept to that one", "[ui][arrangement][links]")
{
    REQUIRE (session.run ("clip.copy(c1, to=9)", {}));
    REQUIRE (session.run ("c1.len = 1bar; c2.len = 1bar", {}));
    selection().selectClip (2, 1, 1);
    auto& offer = canvas().linkOffer();
    CHECK (offer.clip() == 0);
    CHECK (canvas().layout.blocks (0)[0].isLinked);

    addHit (beat);
    addHit (3 * beat);
    CHECK (offer.clip() == 2);
    CHECK (offer.isVisible());
    CHECK (hits() == std::vector<Ticks> { 0, 1, 2, 3, 32, 33, 34, 35 });
    const auto revision = session.revision();
    offer.accept();
    CHECK (session.revision() == revision + 1);
    CHECK (hits() == std::vector<Ticks> { 0, 2, 32, 33, 34, 35 });
    CHECK_FALSE (offer.isVisible());
    CHECK_FALSE (canvas().layout.blocks (0)[0].isLinked);
    REQUIRE (session.undo());
    CHECK (hits() == std::vector<Ticks> { 0, 1, 2, 3, 32, 33, 34, 35 });
}

TEST_CASE_METHOD (Loop, "the offer to change only one clip goes with the change, and comes once", "[ui][arrangement][links]")
{
    REQUIRE (session.run ("clip.copy(c1, to=9)", {}));
    selection().selectClip (2, 1, 1);
    auto& offer = canvas().linkOffer();
    addHit (beat);
    CHECK (offer.clip() == 2);
    REQUIRE (session.undo());
    CHECK (offer.clip() == 0);
    addHit (beat);                      // the first change again
    CHECK (offer.clip() == 2);

    // It is about a clip that can be seen, and goes with it.
    CHECK (offer.isVisible());
    state().axis.origin = 40.0 * bar;
    view->song().refresh();
    CHECK_FALSE (offer.isVisible());
    state().axis.origin = 0.0;
    view->song().refresh();
    CHECK (offer.isVisible());
    offer.dismiss();
    addHit (3 * beat);
    CHECK (offer.clip() == 0);

    selection().selectClip (1, 1, 1);
    REQUIRE (session.run ("notes.add(pat1, '4')", { .author = "agent" }));      // not the user's doing
    CHECK (offer.clip() == 0);
    addHit (2 * beat + beat / 2);
    CHECK (offer.clip() == 1);

    // Taking a change back, or making it again, is none to offer this for.
    offer.dismiss();
    REQUIRE (session.run ("clip.copy(c1, to=20)", {}));
    selection().selectClip (3, 1, 1);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (offer.clip() == 0);
    REQUIRE (session.redo());
    CHECK (offer.clip() == 0);
}

TEST_CASE_METHOD (Loop, "G turns the grid off and on again", "[ui][arrangement]")
{
    state().grid = beat;
    view->song().performAction (Action::toggleSnap);
    CHECK (state().grid == 0);
    view->song().performAction (Action::toggleSnap);
    CHECK (state().grid == beat);
}

//==============================================================================
TEST_CASE_METHOD (Song, "after a thousand random edits the clips that play are the ones painted", "[ui][arrangement][random]")
{
    juce::Random random (20);
    const int tracks[] { kick, hat, group, lead };
    int done = 0;

    const auto check = [&]
    {
        std::set<int> playing, painted;
        for (auto* track : te::getAudioTracks (session.project().edit())) for (auto* clip : track->getClips()) playing.insert (Project::numberOf (clip->state));
        const auto& layout = canvas().layout;

        for (auto& row : layout.rows())
        {
            const auto& blocks = layout.blocks (layout.indexOf (row));
            for (std::size_t i = 0; i < blocks.size(); ++i)
            {
                const auto real = clips::find (session.project(), blocks[i].clip);
                const auto [top, bottom] = ArrangementLayout::heightsOf (row, blocks[i]);
                if (real.start != blocks[i].start || real.end() != blocks[i].end || top >= bottom || top < row.y || bottom > row.bottom()) return false;
                painted.insert (blocks[i].clip);

                for (std::size_t j = 0; j < i; ++j)
                {
                    const auto [otherTop, otherBottom] = ArrangementLayout::heightsOf (row, blocks[j]);
                    const bool isTogether = blocks[j].end - blocks[i].start >= clips::touching && blocks[i].end - blocks[j].start >= clips::touching;
                    if (isTogether && top < otherBottom && otherTop < bottom) return false;
                }
            }
        }

        return playing == painted;
    };

    for (int i = 0; i < 1000; ++i)
    {
        const auto& list = scene().clipList();
        const auto any = [&] { return "c" + std::to_string (list.empty() ? 0 : list[(std::size_t) random.nextInt ((int) list.size())].number); };
        const auto place = [&] { return std::to_string (1 + random.nextInt (12)) + "." + std::to_string (1 + random.nextInt (4)); };
        const std::string over = random.nextBool() ? ", over=cut" : "";
        std::string line;

        switch (list.empty() ? 0 : random.nextInt (14))
        {
            case 0: case 1: line = "clip.add(t" + std::to_string (tracks[random.nextInt (4)]) + ", at=" + place() + ", len=" + std::to_string (1 + random.nextInt (12)) + over + ")"; break;
            case 2: case 3: line = "clip.move(" + any() + ", to=" + place() + over + ")"; break;
            case 4:         line = "clip.copy([" + any() + ", " + any() + "], to=" + place() + ", times=2" + over + ")"; break;
            case 5:         line = "clip.trim(" + any() + ", end=" + place() + over + ")"; break;
            case 6:         line = "clip.trim(" + any() + ", start=" + place() + over + ")"; break;
            case 7:         line = "clip.split(" + any() + ", at=" + place() + ")"; break;
            case 8:         line = "clip.delete(" + any() + ")"; break;
            case 9:         line = "clip.unique(" + any() + ")"; break;
            case 10:        if (session.canUndo()) (void) session.undo(); break;
            case 11:        if (session.canRedo()) (void) session.redo(); break;
            case 12:        state().folded[group] = ! canvas().layout.isFolded (group); view->song().refresh(); break;
            case 13:
                view->perform (random.nextBool() ? Action::drawTool : random.nextBool() ? Action::sliceTool : Action::pointerTool);
                state().cutsBelow = random.nextBool();
                drag (canvas(), { random.nextInt (1000), random.nextInt (200) }, { random.nextInt (1000), random.nextInt (200) });
                break;
        }

        if (! line.empty()) done += session.run (line, {}) ? 1 : 0;        // some ask for what can't be done
        INFO ("step " << i << ": " << line);
        REQUIRE (check());
    }

    CHECK (done > 400);
    look (canvas());
    const auto kept = look (canvas());
    canvas().repaint();
    CHECK (isSame (kept, look (canvas())));
}

TEST_CASE_METHOD (test::UiFixture, "a group of drums is one row with every hit until it is unfolded", "[ui][arrangement][fold]")
{
    REQUIRE (session.run ("k = track.add('Kick'); h = track.add('Hat'); g = track.group('Beat', [k, h]); l = track.add('Lead')\n"
                          "clip.add(g, at=1, len=4bar, notes='Kick: 1 3\nHat: 1 2 3 4')", {}));
    view->setSize (1600, 1000);
    auto& layout = view->song().timeline().layout;
    REQUIRE (layout.rows().size() == 2);
    CHECK (layout.isFolded (3));
    CHECK (layout.blocks (0).size() == 1);
    CHECK (layout.blocks (0)[0].type == ArrangementLayout::Block::Type::whole);
    CHECK (layout.rowShowing (1)->track == 3);

    // The arrow shows its tracks, and hides them again.
    auto& list = view->song().trackList();
    look (list);
    click (list, { 40, 18 });
    CHECK (layout.rows().size() == 4);
    click (list, { 40, 18 });
    CHECK (layout.rows().size() == 2);

    // A clip on one of them wouldn't be in that one clip, so then nothing is folded by itself.
    view->song().viewState().folded.clear();
    view->song().refresh();
    look (list);
    REQUIRE (session.run ("clip.add(t1, at=2, len=1bar, notes='2')", {}));
    CHECK (layout.rows().size() == 4);
    const auto kept = look (list);
    list.repaint();
    CHECK (isSame (kept, look (list)));         // the headers followed

    // Folded by hand, its clip is in a strip below the one of the group.
    view->song().viewState().folded[3] = true;
    view->song().refresh();
    REQUIRE (layout.blocks (0).size() == 2);
    const auto large = ArrangementLayout::heightsOf (layout.rows()[0], layout.blocks (0)[0]), small = ArrangementLayout::heightsOf (layout.rows()[0], layout.blocks (0)[1]);
    CHECK (layout.blocks (0)[1].type == ArrangementLayout::Block::Type::summary);
    CHECK (large.second < small.first);
}

TEST_CASE_METHOD (test::UiFixture, "the song renders the same before and after folding", "[ui][arrangement][fold]")
{
    REQUIRE (session.run ("k = track.add('Kick'); h = track.add('Hat'); g = track.group('Beat', [k, h]); device.add(k, 'drum'); device.add(h, 'drum')\n"
                          "clip.add(g, at=1, len=2bar, notes='Kick: 1 3\nHat: 1 2 3 4'); clip.add(k, at=2, len=2, notes='1.5')", {}));
    view->setSize (1600, 1000);

    const auto render = [&]
    {
        const juce::TemporaryFile file (".wav");
        ExportOptions options;
        options.file = file.getFile();
        auto job = Export::create (session.project(), options);
        REQUIRE (job);
        REQUIRE ((*job)->renderNow());
        const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.getFile().createInputStream().release(), true));
        REQUIRE (reader != nullptr);
        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    };

    const auto open = render();
    CHECK (open.getMagnitude (0, open.getNumSamples()) > 0.01f);
    const auto revision = session.revision();
    auto& list = view->song().trackList();
    click (list, { 40, 18 });
    REQUIRE (view->song().timeline().layout.isFolded (3));
    CHECK (session.revision() == revision);

    const auto folded = render();
    REQUIRE (folded.getNumSamples() == open.getNumSamples());
    float difference = 0.0f;
    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < open.getNumSamples(); ++i) difference = juce::jmax (difference, std::abs (open.getSample (channel, i) - folded.getSample (channel, i)));
    CHECK (difference == 0.0f);
}

TEST_CASE_METHOD (Loop, "a clip lights up under the pointer and fades when it is left", "[ui][arrangement][motion]")
{
    const auto band = [&] { return look (canvas()).getPixelAt (300, canvas().layout.rows()[0].y + 5).getPerceivedBrightness(); };
    const float usual = band();
    hover (at (bar));
    for (int i = 0; i < 6; ++i) frame();
    const float lit = band();
    CHECK (lit > usual);
    hover (at (9 * bar));
    frame();
    CHECK (band() > usual);
    for (int i = 0; i < 20; ++i) frame();
    CHECK (band() == usual);
    test::PaintMarks marks (*view);
    for (int i = 0; i < 5; ++i) frame();
    CHECK (marks.isEmpty());
}

TEST_CASE_METHOD (Loop, "a clip that stops on its way leaves nothing behind", "[ui][arrangement][motion]")
{
    const Moving moving;
    const auto check = [&]
    {
        for (int i = 0; i < 40; ++i) { frame(); look (canvas()); }
        const auto kept = look (canvas());
        canvas().repaint();
        CHECK (isSame (kept, look (canvas())));
    };

    look (canvas());
    REQUIRE (session.run ("clip.split(c1, at=3)", {}));
    REQUIRE (session.run ("c2.start = 10", {}));
    check();
    REQUIRE (session.undo());
    for (int i = 0; i < 4; ++i) { frame(); look (canvas()); }
    REQUIRE (session.undo());           // the piece is halfway when it goes back into the clip
    check();

    // So many at once that none of them moves.
    REQUIRE (session.run ("c1.start = 5", {}));
    for (int i = 0; i < 4; ++i) { frame(); look (canvas()); }
    REQUIRE (session.run ("clip.copy(c1, to=20, times=150)", {}));
    check();
}

TEST_CASE_METHOD (Loop, "slicing from a menu cuts no other clip if its own is gone", "[ui][blade]")
{
    REQUIRE (session.run ("b = track.add('Bass'); clip.add(b, at=1, len=8bar, notes='C2@1')", {}));
    selection().selectClip (2, 2, 2);
    REQUIRE (session.run ("clip.delete(c2)", {}));
    const auto revision = session.revision();
    ClipActions (view->state(), state()).split (2, 4 * bar);
    ClipActions (view->state(), state()).perform (Action::duplicate);
    CHECK (session.revision() == revision);
}

TEST_CASE ("the grid, what clips do to others and folding are kept with the project, not in its history", "[ui][arrangement][fold]")
{
    test::UiFixture first { "k = track.add('Kick'); g = track.group('Beat', [k]); clip.add(k, at=1, notes='1')" };
    first.view->setSize (1600, 1000);
    const auto revision = first.session.revision();
    first.view->song().performAction (Action::coarserGrid);
    const auto grid = first.view->song().viewState().grid;
    test::UiFixture::click (first.view->song().trackList(), { 40, 18 });
    REQUIRE (first.view->song().timeline().layout.isFolded (2));
    CHECK (first.session.revision() == revision);

    commands::Session opened (openProject (*first.engine, first.session.project().edit().state.createCopy()));
    Transport transport (opened.project());
    ui::MainView view (opened, transport, {});
    CHECK (view.song().timeline().layout.isFolded (2));
    CHECK (view.song().viewState().grid == grid);
}

TEST_CASE_METHOD (Loop, "a bar of a longer pattern is opened alone when it is made different", "[ui][blade]")
{
    REQUIRE (session.run ("notes.set(pat1, '1 | 2 | 3 | 4'); pat1.len = 4bar", {}));
    const auto before = hits();
    ClipActions (view->state(), state()).makeBarDifferent (1, 5 * bar + beat);
    const auto& own = *scene().pattern (selection().pattern());
    CHECK (own.length == bar);
    REQUIRE (own.notes.at (1).size() == 1);
    CHECK (own.notes.at (1)[0].start == beat);
    CHECK (scene().clip (selection().clips().at (0))->offset == 0);
    CHECK (hits() == before);
    addHit (0);
    auto expected = before;
    expected.push_back (5 * 4);
    std::sort (expected.begin(), expected.end());
    CHECK (hits() == expected);
}

TEST_CASE_METHOD (Song, "a note clip is dragged to another track that can play it", "[ui][arrangement][gesture]")
{
    REQUIRE (session.run ("other = track.add('Other'); device.add(other, 'wavetable')", {}));
    constexpr int other = 5;
    const auto pattern = scene().clip (3)->pattern;
    const auto steps = session.undoableSteps().size();
    drag (canvas(), at (bar + beat, lead), at (2 * bar + beat, other), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (scene().clip (3)->owner == other);               // already while it is held
    CHECK (scene().pattern (pattern)->owner == other);
    canvas().mouseUp (event (canvas(), at (2 * bar + beat, other), at (bar + beat, lead)));
    CHECK (scene().clip (3)->start == 2 * bar);
    CHECK (canvas().layout.hitTest (canvas().toContent (at (2 * bar + beat, other)), state().axis));
    CHECK_FALSE (canvas().layout.hitTest (canvas().toContent (at (2 * bar + beat, lead)), state().axis));
    CHECK (session.undoableSteps().size() == steps + 1);
    REQUIRE (session.undo());
    CHECK (scene().clip (3)->owner == lead);

    // The clips of a group stay on it.
    drag (canvas(), at (beat, group), at (beat, other));
    CHECK (scene().clip (1)->owner == group);
}

TEST_CASE_METHOD (test::UiFixture, "many clips that are dragged move as pictures until the pointer rests", "[ui][arrangement][gesture]")
{
    REQUIRE (session.run ("a = track.add('Keys'); p = pattern.add(a, len=1bar, notes='C4@1'); c = clip.place(p, at=1); clip.copy(c, to=2, times=19)", {}));
    view->setSize (1600, 1000);
    auto& state = view->song().viewState();
    state.axis = { 192.0, 0.0 };
    state.grid = bar;
    view->song().refresh();
    auto& canvas = view->song().timeline();
    const auto& scene = view->state().scene;
    view->perform (Action::selectAll);
    REQUIRE (view->state().selection.clips().size() == 20);
    const auto at = [&] (Ticks t) { return juce::Point<int> (juce::roundToInt (state.axis.toX (t)), 20); };
    const auto first = [&] { Ticks t = scene.clipList().front().start; for (auto& c : scene.clipList()) t = std::min (t, c.start); return t; };
    const auto steps = session.undoableSteps().size();
    const int shift = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier;

    drag (canvas, at (beat), at (2 * bar + beat), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (canvas.isCarrying());
    CHECK (first() == 0);
    for (int i = 0; i < 20; ++i) frame();
    CHECK (first() == 2 * bar);                     // the pointer rests, so the song hears of it
    CHECK (canvas.isCarrying());

    SECTION ("let go")
    {
        canvas.mouseDrag (event (canvas, at (3 * bar + beat), at (beat)));
        canvas.mouseUp (event (canvas, at (3 * bar + beat), at (beat)));
        CHECK (first() == 3 * bar);
        CHECK (session.undoableSteps().size() == steps + 1);
    }

    SECTION ("given up")
    {
        REQUIRE (canvas.cancelDrag());
        CHECK (first() == 0);
        CHECK (session.undoableSteps().size() == steps);
    }

    SECTION ("as copies")
    {
        REQUIRE (canvas.cancelDrag());
        drag (canvas, at (beat), at (24 * bar + beat), shift);
        CHECK (scene.clipList().size() == 40);
        CHECK (first() == 0);
        CHECK (view->state().selection.clips().size() == 20);
        CHECK (session.undoableSteps().size() == steps + 1);
    }

    CHECK_FALSE (canvas.isCarrying());
}

TEST_CASE_METHOD (Song, "every pixel of the timeline is painted, however far it is zoomed", "[ui][arrangement][paint]")
{
    REQUIRE (session.run ("clip.place(pat1, at=9, len=1.5); clip.place(pat1, at=9.3, len=2bar); automation.set(t4.vol, '1=0dB 5=-6dB')", {}));
    view->song().toggleAutomation (lead);

    const auto picture = [&] (float scale, juce::Colour before)
    {
        juce::Image image (juce::Image::RGB, juce::roundToInt ((float) canvas().getWidth() * scale), juce::roundToInt ((float) canvas().getHeight() * scale), false, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.fillAll (before);
        g.addTransform (juce::AffineTransform::scale (scale));
        canvas().paint (g);
        return image;
    };

    for (const float scale : { 1.0f, 1.5f, 2.0f })
        for (const TimeAxis axis : { TimeAxis { 96.0, 0.0 }, TimeAxis { 37.3, 5000.0 }, TimeAxis { 700.0, 100.0 }, TimeAxis { 5000.0, 0.0 } })
        {
            INFO ("scale " << scale << ", " << axis.ticksPerPixel << " ticks for a pixel");
            state().axis = axis;
            const auto a = picture (scale, juce::Colours::black), b = picture (scale, juce::Colours::white);
            int different = 0;
            for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) different += a.getPixelAt (x, y) != b.getPixelAt (x, y);
            CHECK (different == 0);
        }
}

TEST_CASE ("a clip shows a slide as the way from the note that it bends", "[ui][clips]")
{
    PatternItem pattern;
    pattern.length = 4 * notation::ticksPerBeat;
    pattern.channels = { 1 };
    auto& notes = pattern.notes[1];
    notation::Note held, slide;
    held.length = 4 * notation::ticksPerBeat;
    held.pitch = 36;
    slide.start = 2 * notation::ticksPerBeat;
    slide.length = notation::ticksPerBeat;
    slide.pitch = 48;
    slide.slide = true;
    notes = { held, slide };

    const auto overview = ClipOverview::of (pattern, 1);
    REQUIRE (overview.marks.size() == 2);
    CHECK_FALSE (overview.marks[0].bentFrom);
    REQUIRE (overview.marks[1].bentFrom);
    CHECK (*overview.marks[1].bentFrom == overview.marks[0].y);
    CHECK (overview.marks[1].y < overview.marks[0].y);
}
