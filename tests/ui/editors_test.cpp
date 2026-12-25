#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat, step = beat / 4;

struct Beat : UiFixture
{
    Beat() : UiFixture (R"(a = track.add('Kick')
b = track.add('Hat')
c = track.add('Bass')
g = track.group('Beat', [a, b, c])
clip.add(g, at=1, len=2bar, notes='Kick: 1 3
Bass: C2@1:1 E2@2:1'))")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (View::steps);
    }

    StepsView& steps()                      { return dynamic_cast<StepsView&> (*view->views().pane (View::steps)); }
    StepsCanvas& rows()                     { return steps().rows(); }
    const NoteList& lane (int track)        { static const NoteList none; const auto& n = view->state().scene.pattern (1)->notes; return n.count (track) > 0 ? n.at (track) : none; }

    juce::Point<int> cell (int row, int index)
    {
        StepLayout layout { step, bar, bar };
        layout.fitTo (rows().getWidth() - StepsCanvas::headerWidth);
        return { StepsCanvas::headerWidth + layout.xOf (index) + 8, (int) ((row + 0.5) * rows().rowHeight()) };
    }

    static constexpr int left = juce::ModifierKeys::leftButtonModifier, right = juce::ModifierKeys::rightButtonModifier;
};
}

TEST_CASE_METHOD (Beat, "clicking a step turns it on and off", "[ui][steps]")
{
    click (rows(), cell (1, 5));
    REQUIRE (lane (2).size() == 1);
    CHECK (lane (2)[0].start == 5 * step);
    CHECK (lane (2)[0].length == step);
    click (rows(), cell (1, 5));
    CHECK (lane (2).empty());
    CHECK (lane (1).size() == 2);
}

TEST_CASE_METHOD (Beat, "dragging paints steps as one undo step", "[ui][steps][gesture]")
{
    const auto revision = session.revision();
    drag (rows(), cell (1, 0), cell (1, 15));
    CHECK (lane (2).size() == 16);
    CHECK (session.revision() == revision + 1);

    // Starting on a step that is on clears, and the right button always does.
    drag (rows(), cell (1, 0), cell (1, 3));
    CHECK (lane (2).size() == 12);
    drag (rows(), cell (1, 2), cell (1, 7), right);
    CHECK (lane (2).size() == 8);
}

TEST_CASE_METHOD (Beat, "Alt drags velocity and Shift repeats", "[ui][steps]")
{
    const auto at = cell (0, 0);
    drag (rows(), at, at.translated (0, 30), left | juce::ModifierKeys::altModifier);
    CHECK (lane (1)[0].velocity == 70);
    click (rows(), at, left | juce::ModifierKeys::shiftModifier);
    REQUIRE (lane (1).size() == 3);
    CHECK (lane (1)[1].start == step / 2);
}

TEST_CASE_METHOD (Beat, "a melody opens in Notes instead of being overwritten", "[ui][steps]")
{
    click (rows(), cell (2, 4));
    CHECK (lane (3).size() == 2);
    CHECK (view->views().isInFront (View::notes));
    CHECK (dynamic_cast<NotesView&> (*view->views().pane (View::notes)).viewState().shown.track() == 3);
}

TEST_CASE_METHOD (Beat, "a low step editor ends below a whole row", "[ui][steps]")
{
    auto& pane = steps();

    for (int height = 160; height < 260; height += 7)
    {
        INFO (height);
        pane.setSize (1000, height);
        CHECK ((rows().getHeight() >= rows().idealHeight() || rows().getHeight() % rows().rowHeight() == 0));
    }
}

TEST_CASE_METHOD (Beat, "the dot mutes a row", "[ui][steps]")
{
    click (rows(), { 10, rows().rowHeight() + rows().rowHeight() / 2 });
    CHECK (view->state().scene.track (2)->mute);
}

//==============================================================================
TEST_CASE_METHOD (Beat, "the key of a view opens it, and puts it away again when it is in use", "[ui][shell]")
{
    auto& views = view->views();
    view->perform (Action::showNotes);
    CHECK (views.isInFront (View::notes));
    CHECK (view->focused() == View::notes);
    view->perform (Action::showNotes);
    CHECK_FALSE (views.isInFront (View::notes));
    CHECK (view->focused() == View::song);
    view->perform (Action::showSteps);
    CHECK (views.isInFront (View::steps));

    // Seen but not in use, it only gets the keyboard.
    view->perform (Action::showArrangement);
    view->perform (Action::showSteps);
    CHECK (views.isInFront (View::steps));
    CHECK (view->focused() == View::steps);

    view->perform (Action::maximizeMixer);
    CHECK (views.isMaximized());
    CHECK_FALSE (view->song().isVisible());
    CHECK (view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (views.isMaximized());
    CHECK (view->song().isVisible());
}

TEST_CASE ("no shortcut is used twice", "[ui][shell]")
{
    std::vector<juce::KeyPress> seen;

    for (auto& a : allActions())
        for (auto& k : a.keys)
        {
            INFO (a.name << " " << k.getTextDescription());
            CHECK (std::find (seen.begin(), seen.end(), k) == seen.end());
            seen.push_back (k);
        }
}

TEST_CASE_METHOD (Beat, "undo during a drag takes the drag back", "[ui][shell][gesture]")
{
    const auto revision = session.revision();
    drag (rows(), cell (1, 0), cell (1, 7), left, false);
    CHECK (lane (2).size() == 8);
    view->perform (Action::undo);
    CHECK (lane (2).empty());
    CHECK (session.revision() == revision);
    CHECK_FALSE (session.isInGesture());
}

TEST_CASE_METHOD (Beat, "the loop has three modes, and one of them follows the editors", "[ui][shell][loop]")
{
    transport.setLoopRange ({ 4 * bar, 8 * bar });
    view->perform (Action::loopClip);
    CHECK (transport.isLooping());
    CHECK (transport.loopRange() == Transport::Range { 0, bar });

    REQUIRE (session.run ("x = clip.add(t1, at=9, len=2bar, notes='1')", {}));
    const auto& added = view->state().scene.clipList().back();
    view->state().selection.selectClip (added.number, added.owner, added.pattern);
    CHECK (transport.loopedClip() == added.number);
    CHECK (transport.loopRange().start == 8 * bar);

    view->perform (Action::loopSong);
    CHECK (transport.loopRange() == Transport::Range { 0, 10 * bar });
    view->state().selection.clear();
    view->state().selection.setRange (ui::TimeRange { bar, 3 * bar });
    view->perform (Action::loop);
    CHECK (transport.loopMode() == LoopMode::range);
    CHECK (transport.loopRange() == Transport::Range { bar, 3 * bar });
    view->perform (Action::loop);
    CHECK_FALSE (transport.isLooping());
}

TEST_CASE_METHOD (Beat, "a short song is repeated from the Edit menu", "[ui][shell]")
{
    REQUIRE (view->state().scene.length() < 16 * bar);
    view->perform (Action::repeatTo16);
    CHECK (view->state().scene.length() == 16 * bar);
    REQUIRE (session.undo());
    CHECK (view->state().scene.length() < 16 * bar);
}

TEST_CASE ("views work on a project with nothing in it", "[ui][shell]")
{
    UiFixture ui;
    ui.view->setSize (1600, 1000);
    juce::Image image (juce::Image::ARGB, 1600, 1000, true, juce::SoftwareImageType());

    for (auto a : { Action::showNotes, Action::showSteps, Action::showMixer, Action::showDevices, Action::newPattern, Action::duplicatePattern, Action::play, Action::play,
                    Action::loop, Action::loopClip, Action::loopSong, Action::selectAll, Action::remove, Action::zoomToFit, Action::nextTrack, Action::undo })
    {
        ui.view->perform (a);
        ui.view->frameClock().tick (1.0);
        juce::Graphics g (image);
        ui.view->paintEntireComponent (g, true);
    }

    REQUIRE (ui.session.run ("sound.add('Glass Bell')", {}));
    ui.view->perform (Action::newPattern);
    CHECK (ui.view->state().target().added.has_value());
    CHECK (ui.view->state().scene.patternList().empty());           // until the first note
}
