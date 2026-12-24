#include "UiFixture.h"
#include "commands/Properties.h"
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
    CHECK (points().size() > 20);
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
