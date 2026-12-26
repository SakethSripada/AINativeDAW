#include "PaintMarks.h"
#include "UiFixture.h"
#include "commands/Properties.h"
#include "ui/controls/EmptyState.h"
#include "ui/support/ChannelValues.h"
#include "ui/support/TrackMenu.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using daw::test::UiFixture;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

/** A track with a filter whose cutoff is automated, and a track without anything. */
struct Automated : UiFixture
{
    Automated() : UiFixture (R"(a = track.add('Keys')
b = track.add('Bass')
clip.add(a, at=1, len=8bar, notes='C4@1')
f = device.add(a, 'filter')
automation.set(f.cutoff, '1=200Hz 3=2kHz 5=2kHz 7=200Hz'))")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        state().axis = { 192.0, 0.0 };      // a beat is 20 pixels
        state().grid = bar;
        view->song().toggleAutomation (keys);
    }

    ArrangementState& state()               { return view->song().viewState(); }
    ArrangementCanvas& canvas()             { return view->song().timeline(); }
    const Scene& scene()                    { return view->state().scene; }
    const std::vector<AutomationPoint>& points()    { const auto* item = scene().curve (cutoff); REQUIRE (item != nullptr); return item->points; }

    juce::Point<int> at (Ticks t, float level, std::size_t lane = 0)
    {
        REQUIRE (lane < canvas().layout.lanes().size());
        const float low = (float) canvas().layout.lanes()[lane].bottom() - 7.0f;
        return { juce::roundToInt (state().axis.toX (t)), juce::roundToInt (low - level * (float) (ArrangementState::laneHeight - 13)) - state().top() };
    }

    void doubleClick (juce::Point<int> p)   { canvas().mouseDoubleClick (event (canvas(), p, p, juce::ModifierKeys::leftButtonModifier, 2)); }

    static constexpr int keys = 1, bass = 2;
    static constexpr int shift = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier;
    static constexpr int alt = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier;
    static constexpr int right = juce::ModifierKeys::rightButtonModifier;
    const AutomationKey cutoff { { Kind::device, 1 }, "cutoff" };
};
}

TEST_CASE_METHOD (Automated, "lanes make room below their track", "[ui][automation]")
{
    auto& layout = canvas().layout;
    REQUIRE (layout.lanes().size() == 1);
    CHECK (layout.lanes()[0].key == cutoff);
    CHECK (scene().curve (cutoff)->name == "Filter, Cutoff");
    CHECK (layout.rowOf (bass)->y == layout.rowOf (keys)->bottom() + ArrangementState::laneHeight);
    CHECK (layout.rowAt (layout.lanes()[0].y + 5) == nullptr);
    CHECK (layout.rowOrLanesAt (layout.lanes()[0].y + 5)->track == keys);

    view->song().toggleAutomation (keys);
    CHECK (layout.lanes().empty());
    view->song().toggleAutomation (bass);               // it has none, so its level is offered
    REQUIRE (layout.lanes().size() == 1);
    CHECK (layout.lanes()[0].key == AutomationKey { trackRef (bass), "vol" });
    view->song().toggleAutomation (masterChannel);
    CHECK (layout.lanes().size() == 2);
    CHECK (layout.rows().back().track == masterChannel);
}

TEST_CASE_METHOD (Automated, "dragging a point moves it by the grid between its neighbors", "[ui][automation][gesture]")
{
    const auto before = points();
    REQUIRE (before.size() == 4);
    const auto steps = session.undoableSteps().size();

    drag (canvas(), at (2 * bar, before[1].level), at (3 * bar, before[1].level));
    CHECK (points()[1].at == 3 * bar);
    CHECK (points()[1].level == Approx (before[1].level).margin (0.04));
    CHECK (session.undoableSteps().size() == steps + 1);

    drag (canvas(), at (3 * bar, before[1].level), at (12 * bar, before[1].level));
    CHECK (points()[1].at == 4 * bar);                  // where the next one is
    CHECK (points().size() == 4);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (points() == before);

    // Straight up leaves the time alone. The other points keep their exact values.
    drag (canvas(), at (0, before[0].level), at (0, before[0].level + 0.3f));
    CHECK (points()[0].at == 0);
    CHECK (points()[0].level > before[0].level + 0.2f);
    CHECK (points()[3].level == before[3].level);
}

TEST_CASE_METHOD (Automated, "Escape takes a point back", "[ui][automation][gesture]")
{
    const auto before = points();
    drag (canvas(), at (2 * bar, before[1].level), at (3 * bar, 0.1f), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (points() != before);
    REQUIRE (canvas().cancelDrag());
    CHECK (points() == before);
    CHECK_FALSE (session.isInGesture());
}

TEST_CASE_METHOD (Automated, "dragging a line bends it the way the pointer goes", "[ui][automation][gesture]")
{
    const auto before = points();
    const float low = before[0].level, high = before[1].level, middle = (low + high) / 2.0f;
    drag (canvas(), at (bar, middle), at (bar, middle + 0.25f));
    CHECK (points()[0].bend < 0.0f);                    // rises early
    CHECK (levelAt (points(), bar) > middle + 0.05f);

    // The line downward bends the other way for the same movement.
    drag (canvas(), at (5 * bar, middle), at (5 * bar, middle + 0.25f));
    CHECK (points()[2].bend > 0.0f);
    CHECK (levelAt (points(), 5 * bar) > middle + 0.05f);

    // A flat one moves with both its ends.
    drag (canvas(), at (3 * bar, high), at (3 * bar, high - 0.3f));
    CHECK (points()[1].level < high - 0.2f);
    CHECK (points()[1].level == points()[2].level);
}

TEST_CASE_METHOD (Automated, "a double click adds a point and a right click deletes one", "[ui][automation]")
{
    const auto before = points();
    doubleClick (at (6 * bar + bar, 0.9f));
    REQUIRE (points().size() == 5);
    CHECK (points()[4].at == 7 * bar);
    CHECK (points()[4].level == Approx (0.9).margin (0.03));

    // On the line it adds a point that changes nothing yet.
    doubleClick (at (bar, levelAt (before, bar)));
    REQUIRE (points().size() == 6);
    CHECK (points()[1].level == Approx (levelAt (before, bar)).margin (0.001));

    click (canvas(), at (7 * bar, points()[5].level), right);
    CHECK (points().size() == 5);

    // The lane stays when its last point goes.
    for (int i = 0; i < 5; ++i) click (canvas(), at (points()[0].at, points()[0].level), right);
    CHECK (scene().curve (cutoff) == nullptr);
    CHECK (canvas().layout.lanes().size() == 1);
    doubleClick (at (0, 0.5f));
    CHECK (points().size() == 1);
}

TEST_CASE_METHOD (Automated, "the draw tool draws over what was there", "[ui][automation][gesture]")
{
    view->perform (Action::drawTool);
    const auto before = points();
    drag (canvas(), at (bar, 0.0f), at (3 * bar, 1.0f));
    CHECK (points().front() == before.front());
    CHECK (points().back() == before.back());
    CHECK (points().size() <= 12);                      // a straight stroke needs few
    for (std::size_t i = 1; i + 1 < points().size(); ++i) CHECK (points()[i - 1].at < points()[i].at);
    CHECK (levelAt (points(), 2 * bar) == Approx (0.5).margin (0.05));
}

TEST_CASE_METHOD (Automated, "lanes draw the curve as the engine plays it", "[ui][automation]")
{
    auto* parameter = commands::parameterOf (session.project(), cutoff.ref, *commands::findProperty (session.project(), cutoff.ref, cutoff.property));
    REQUIRE (parameter != nullptr);

    for (const float bend : { 0.0f, 0.3f, -0.3f, 0.5f, 0.8f, -0.8f, 0.98f, -0.98f, 1.0f })
    {
        setCurve (view->state(), cutoff, { { 0, 0.2f, bend }, { 4 * bar, 0.9f, bend }, { 8 * bar, 0.1f, 0.0f } });

        for (Ticks t = beat / 2; t < 8 * bar; t += beat)
        {
            const auto time = session.project().edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t)));
            INFO ("bend " << bend << " at beat " << notation::toBeats (t));
            CHECK (levelAt (points(), t) == Approx (parameter->valueRange.convertTo0to1 (te::getValueAt (*parameter, time))).margin (0.002));
        }
    }
}

TEST_CASE_METHOD (Automated, "lanes write values as the controls do, and read them back", "[ui][automation]")
{
    const auto check = [&] (const AutomationKey& key, const char* typed, const juce::String& shown)
    {
        INFO (typed);
        const auto value = AutomatedValue::find (session.project(), key);
        REQUIRE (value);
        const auto level = value->levelFor (typed);
        REQUIRE (level);
        CHECK (value->textFor (*level) == shown);
        const auto again = value->levelFor (shown);
        REQUIRE (again);
        CHECK (value->textFor (*again) == shown);
    };

    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    check (cutoff, "1000", "1.00 kHz");
    check (cutoff, "2.5kHz", "2.50 kHz");
    check ({ trackRef (bass), "vol" }, "-9.8", minus + "9.8 dB");
    check ({ trackRef (bass), "vol" }, "-9.8 dB", minus + "9.8 dB");
    check ({ trackRef (bass), "pan" }, "20 L", "20 L");
    check ({ trackRef (bass), "pan" }, "0", "Center");
    CHECK_FALSE (AutomatedValue::find (session.project(), cutoff)->levelFor ("loud"));
}

TEST_CASE_METHOD (Automated, "the scene follows automation through every kind of edit", "[ui][automation][scene]")
{
    const auto check = [&]
    {
        const Scene fresh (session.project());
        REQUIRE (scene().automationList().size() == fresh.automationList().size());
        for (std::size_t i = 0; i < fresh.automationList().size(); ++i)
        {
            CHECK (scene().automationList()[i].key == fresh.automationList()[i].key);
            CHECK (scene().automationList()[i].name == fresh.automationList()[i].name);
            CHECK (scene().automationList()[i].points == fresh.automationList()[i].points);
        }
    };

    for (const char* script : { "automation.set(t2.vol, '1=-60dB 5=-6dB')", "automation.set(d1.cutoff, '3=1kHz', bars=2..4)", "automation.set(master.vol, '1=0dB 9=-60dB')",
                                "song.tempo = 90", "section.add('A', at=1)", "section.add('B', at=5)", "track.move(t2, after=t1)", "d1.active = off",
                                "automation.clear(t2.vol)", "device.delete(d1)", "track.delete(t2)" })
    {
        INFO (script);
        const auto done = session.run (script, {});
        if (! done) FAIL (done.error().message);
        check();
    }

    while (session.canUndo()) { REQUIRE (session.undo()); check(); }
}

TEST_CASE_METHOD (Automated, "what a hand does while the song plays becomes a curve, and the one from before goes on after it", "[ui][automation]")
{
    const AutomationKey level { trackRef (bass), "vol" };
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    Ticks now = 2 * bar;
    std::optional<Transport::Range> loop;
    const auto text = [&] (Ticks t) { return AutomatedValue::find (session.project(), level)->textFor (levelAt (scene().curve (level)->points, t)); };

    AutomationWriter writer (session.project(), { [&] { return now; }, [&] { return loop; } });
    REQUIRE (session.beginGesture ("Level"));
    const auto set = [&] (Ticks at, const char* value)
    {
        now = at;
        writer.write ({ { level.ref, level.property, value } });
        REQUIRE (session.updateGestureWith ([&] (commands::Transaction& t) { return writer.draw (t, false); }));
    };
    const auto letGo = [&] (Ticks at)
    {
        now = at;
        writer.finish();
        REQUIRE (session.updateGestureWith ([&] (commands::Transaction& t) { return writer.draw (t, true); }));
        session.commitGesture();
        REQUIRE (scene().curve (level) != nullptr);
    };

    SECTION ("once")
    {
        set (2 * bar, "-6");
        CHECK (text (9 * bar) == minus + "6.0 dB");             // it holds as long as the hand is there
        set (3 * bar, "-20");
        letGo (4 * bar);
        CHECK (text (bar) == "0.0 dB");                         // where it was, before and after
        CHECK (text (2 * bar) == minus + "6.0 dB");
        CHECK (text (3 * bar) == minus + "20.0 dB");
        CHECK (text (4 * bar - 10) == minus + "20.0 dB");
        CHECK (text (4 * bar + 10) == "0.0 dB");
        CHECK (scene().curve (level)->points.size() <= 6);
    }

    SECTION ("around a loop")
    {
        loop = Transport::Range { bar, 5 * bar };
        set (4 * bar, "-6");
        set (2 * bar, "-20");
        letGo (3 * bar);
        CHECK (text (bar / 2) == "0.0 dB");
        CHECK (text (bar + 10) == minus + "6.0 dB");            // held from the end on through the start
        CHECK (text (3 * bar - 10) == minus + "20.0 dB");
        CHECK (text (3 * bar + 10) == "0.0 dB");
        CHECK (text (4 * bar + 10) == minus + "6.0 dB");
        CHECK (text (5 * bar + 10) == "0.0 dB");
    }

    REQUIRE (session.undo());
    CHECK (scene().curve (level) == nullptr);
}

TEST_CASE_METHOD (Automated, "controls write automation only when asked, and while the song plays", "[ui][automation][gesture]")
{
    auto& w = view->state();
    const AutomationKey level { trackRef (bass), "vol" };
    const auto move = [&]
    {
        ProjectDrag drag (w, "Level");
        CHECK (drag.update ({ { level.ref, level.property, "-6" } }));
        drag.commit();
    };

    transport.play();
    REQUIRE (transport.isPlaying());
    move();
    CHECK (scene().curve (level) == nullptr);
    CHECK (scene().track (bass)->volume == Approx (-6).margin (0.05));
    REQUIRE (session.undo());

    view->perform (Action::writeAutomation);
    REQUIRE (w.writesAutomation());
    const auto before = session.undoableSteps().size();
    move();
    CHECK (scene().curve (level) != nullptr);
    CHECK (session.undoableSteps().size() == before + 1);
    REQUIRE (session.undo());
    CHECK (scene().curve (level) == nullptr);

    // Nothing opens below a hand that is busy, only once the song has stopped.
    move();
    w.showWritten();
    CHECK (state().openLanes.count (bass) == 0);
    transport.stop();
    w.showWritten();
    CHECK (state().openLanes.count (bass) == 1);
    REQUIRE (session.undo());

    move();
    CHECK (scene().curve (level) == nullptr);
}

TEST_CASE_METHOD (Automated, "the control that was moved last is automated with one key", "[ui][automation]")
{
    view->state().setProperty (trackRef (bass), "pan", "20");
    view->perform (Action::showTouched);
    const auto& lanes = canvas().layout.lanes();
    CHECK (std::any_of (lanes.begin(), lanes.end(), [&] (auto& l) { return l.key == AutomationKey { trackRef (bass), "pan" }; }));
}

TEST_CASE_METHOD (Automated, "several points of a lane are selected, moved, nudged and deleted at once", "[ui][automation][gesture]")
{
    const auto before = points();
    auto& lanes = canvas().laneEditor();
    const auto steps = session.undoableSteps().size();
    const float high = before[1].level;

    // A rectangle around the two in the middle.
    drag (canvas(), at (bar + beat, 1.0f).translated (0, -5), at (4 * bar + beat, high - 0.2f));
    REQUIRE (lanes.selectedOn (cutoff).size() == 2);
    CHECK (session.undoableSteps().size() == steps);

    SECTION ("dragged by one of them")
    {
        drag (canvas(), at (2 * bar, high), at (3 * bar, high - 0.3f));
        REQUIRE (points().size() == 4);
        CHECK (points()[0] == before[0]);
        CHECK (points()[1].at == 3 * bar);
        CHECK (points()[2].at == 5 * bar);
        CHECK (points()[1].level < high - 0.2f);
        CHECK (points()[1].level == Approx (points()[2].level).margin (0.001));
        CHECK (session.undoableSteps().size() == steps + 1);
        CHECK (lanes.selectedOn (cutoff).size() == 2);

        // Past the last one, which goes.
        drag (canvas(), at (3 * bar, points()[1].level), at (5 * bar, points()[1].level));
        CHECK (points().size() == 3);
    }

    SECTION ("given up")
    {
        drag (canvas(), at (2 * bar, high), at (3 * bar, 0.2f), juce::ModifierKeys::leftButtonModifier, false);
        REQUIRE (canvas().cancelDrag());
        CHECK (points() == before);
        CHECK (lanes.selectedOn (cutoff).size() == 2);
        CHECK (view->song().stepBack());                    // then Escape lets go of them
        CHECK_FALSE (lanes.hasSelection());
    }

    SECTION ("by keys")
    {
        view->song().performAction (Action::nudgeRight);
        CHECK (points()[1].at == 3 * bar);
        CHECK (points()[2].at == 5 * bar);
        view->song().performAction (Action::nudgeDown);
        CHECK (points()[1].level < high);
        REQUIRE (view->song().canPerform (Action::remove));
        view->song().performAction (Action::remove);
        CHECK (points().size() == 2);
        CHECK (scene().clipList().size() == 1);
        CHECK_FALSE (lanes.hasSelection());
    }

    SECTION ("a clip takes the keys back")
    {
        view->state().selection.selectClip (1, keys, 1);
        CHECK_FALSE (lanes.hasSelection());
        view->song().performAction (Action::remove);
        CHECK (scene().clipList().empty());
        CHECK (points().size() == 4);
    }
}

TEST_CASE_METHOD (Automated, "a stretch of a lane is copied to another place and another lane", "[ui][automation]")
{
    const AutomationKey level { trackRef (bass), "vol" };
    auto& lanes = canvas().laneEditor();
    state().copiedCurve = ArrangementState::CopiedCurve { cutoff, { 0, 2 * bar } };
    const auto before = points();
    lanes.paste (cutoff, 8 * bar);
    CHECK (levelAt (points(), 9 * bar) == Approx (levelAt (before, bar)).margin (0.001));
    CHECK (levelAt (points(), bar) == Approx (levelAt (before, bar)).margin (0.001));
    lanes.paste (level, 0);
    REQUIRE (scene().curve (level) != nullptr);
    CHECK (levelAt (scene().curve (level)->points, bar) == Approx (levelAt (before, bar)).margin (0.01));
}

TEST_CASE_METHOD (Automated, "automation goes along with a clip that is dragged, unless it is to stay", "[ui][automation][gesture]")
{
    const auto before = points();
    const auto* row = canvas().layout.rowOf (keys);
    const auto on = [&] (Ticks t) { return juce::Point<int> (juce::roundToInt (state().axis.toX (t)), row->y + 25 - state().top()); };
    drag (canvas(), on (bar), on (3 * bar));
    CHECK (levelAt (points(), 4 * bar) == Approx (levelAt (before, 2 * bar)).margin (0.001));
    REQUIRE (session.undo());

    state().movesAutomation = false;
    drag (canvas(), on (bar), on (3 * bar));
    CHECK (points() == before);
}

TEST_CASE_METHOD (Automated, "faders and pans show where automation has them", "[ui][automation][mixer]")
{
    REQUIRE (session.run ("t1.vol = -3; t2.vol = -3; automation.set(t2.vol, '1=-24dB_ 5=-6dB'); automation.set(t2.pan, '1=-50_ 5=50')", {}));
    view->views().open (View::mixer);
    auto& strips = dynamic_cast<MixerView&> (*view->views().pane (View::mixer));

    const auto shownAt = [&] (Ticks t)
    {
        transport.setPosition (t);
        strips.strip (bass)->showValues();
        const auto now = ChannelValues::now (view->state(), bass);
        CHECK (find<Fader> (*strips.strip (bass))->getValue() == Approx (now.volume).margin (0.01));
        return now;
    };

    CHECK (shownAt (bar).volume == Approx (-24).margin (0.1));
    CHECK (shownAt (bar).pan == Approx (-50).margin (0.5));
    CHECK (shownAt (5 * bar).volume == Approx (-6).margin (0.1));
    CHECK (shownAt (5 * bar).pan == Approx (50).margin (0.5));

    // The number below the fader goes with it.
    auto& strip = *strips.strip (bass);
    test::PaintMarks marks (strip);
    transport.setPosition (bar);
    strip.showValues();
    CHECK (marks.take().getBounds().getBottom() > find<Fader> (strip)->getBottom());

    CHECK (find<Fader> (*strips.strip (bass))->isAutomated());
    CHECK (ChannelValues::now (view->state(), keys).volume == Approx (-3).margin (0.01));       // a fader without a curve is where it was set
    CHECK_FALSE (find<Fader> (*strips.strip (keys))->isAutomated());
}

TEST_CASE_METHOD (Automated, "the editors say what is missing on the track that is selected", "[ui][steps]")
{
    REQUIRE (session.run ("track.add('Silent')", {}));
    view->views().open (View::steps);
    view->state().selectTrack (3);
    auto* empty = find<EmptyState> (*view->views().pane (View::steps));
    REQUIRE (empty != nullptr);
    CHECK (empty->isVisible());
    CHECK (empty->shownText() == "No sound");
}

TEST_CASE_METHOD (Automated, "lanes keep their order when one gets its first point", "[ui][automation]")
{
    const auto& lanes = canvas().layout.lanes();
    const auto shown = [&] { std::vector<std::string> names; for (auto& l : lanes) names.push_back (l.key.property); return names; };
    view->song().showAutomation ({ { Kind::track, keys }, "vol" });
    view->song().showAutomation ({ { Kind::track, keys }, "pan" });
    const std::vector<std::string> order { "cutoff", "vol", "pan" };
    REQUIRE (shown() == order);
    REQUIRE (session.run ("automation.set(t1.pan, '1=0 3=50')", {}));
    CHECK (shown() == order);
}

TEST_CASE ("the values of a large synth are divided by its parts", "[ui][automation]")
{
    UiFixture ui { "k = track.add('Keys'); device.add(k, 'synth')" };
    REQUIRE (ui.problem.empty());
    const auto menu = automationMenu (ui.view->state(), ui.view->state().scene.trackList().front().number);
    bool hasCutoff = false;
    std::function<int (const juce::PopupMenu&, const juce::String&)> longest = [&] (const juce::PopupMenu& m, const juce::String& name)
    {
        int rows = 0, most = 0;
        for (juce::PopupMenu::MenuItemIterator i (m); i.next(); ++rows)
        {
            hasCutoff = hasCutoff || (name == "Filter 1" && i.getItem().text == "Cutoff");
            if (i.getItem().subMenu != nullptr) most = std::max (most, longest (*i.getItem().subMenu, i.getItem().text));
        }
        return std::max (rows, most);
    };
    CHECK (longest (menu, {}) <= 32);
    CHECK (hasCutoff);
}
