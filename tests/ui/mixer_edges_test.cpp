#include "UiFixture.h"
#include "ui/devices/ShownDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;
using Catch::Approx;

/** What goes wrong in a mixer when several things happen at once. */
namespace
{
struct Edges : UiFixture
{
    Edges() : UiFixture (R"(a = track.add('Bass')
b = track.add('Keys')
c = track.add('Voice')
r = track.add('Room')
e = track.add('Echo')
device.add(a, 'eq')
device.add(a, 'filter')
send.add(a, to=r, level=-12)
send.add(b, to=r, level=-30)
send.add(r, to=e, level=-12))")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->views().open (View::mixer);
    }

    MixerView& mixer()                          { return dynamic_cast<MixerView&> (*view->views().pane (View::mixer)); }
    MixerStrip& strip (int channel)             { return *mixer().strip (channel); }
    Scene& scene()                              { return view->state().scene; }
    Selection& selection()                      { return view->state().selection; }
    Fader& fader (int channel)                  { return *find<Fader> (strip (channel)); }
    double level (int track)                    { return scene().track (track)->volume; }

    void run (const juce::String& script)
    {
        const auto done = session.run (script.toStdString(), {});
        if (! done) FAIL (done.error().message);
    }

    std::optional<double> send (int from, int to)
    {
        for (auto& s : scene().track (from)->sends) if (s.to == to) return s.level;
        return {};
    }

    std::vector<std::string> types (int channel)
    {
        std::vector<std::string> list;
        for (auto& d : scene().devicesOn (channel)) list.push_back (d.type);
        return list;
    }

    double limiterGain()
    {
        for (auto& d : scene().devicesOn (masterChannel))
            if (d.type == "limiter") return ShownDevice (view->state(), d.number).value ("gain");
        return -1.0;
    }
};
}

TEST_CASE_METHOD (Edges, "a turn of the wheel over a fader is one step and leaves the project free", "[ui][mixer][wheel]")
{
    const auto revision = session.revision();
    auto& f = fader (1);
    juce::Thread::sleep (160);                  // a wheel that scrolls past changes nothing
    juce::MouseWheelDetails notch { 0.0f, -0.25f, false, false, false };
    for (int i = 0; i < 4; ++i) f.mouseWheelMove (event (f, { 10, 60 }, { 10, 60 }), notch);
    CHECK (level (1) < -0.5);
    CHECK (session.isInGesture());
    frame();
    frame (1.0);
    CHECK_FALSE (session.isInGesture());
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (level (1) == Approx (0.0).margin (0.001));
}

TEST_CASE_METHOD (Edges, "a silent strip that comes up doesn't take the others along", "[ui][mixer]")
{
    run ("t1.vol = -100; t2.vol = -10");
    selection().setTracks ({ 1, 2 }, 1);
    drag (fader (1), { 10, 60 }, { 10, 0 });
    CHECK (level (1) > -60.0);
    CHECK (level (2) == Approx (-10.0).margin (0.01));
}

TEST_CASE_METHOD (Edges, "a new send from several strips leaves those that are there, and what would go around", "[ui][mixer][sends]")
{
    // Voice begins one. Bass and Keys have theirs, and Echo hears Room.
    selection().setTracks ({ 1, 2, 3, 5 }, 3);
    const auto revision = session.revision();
    const auto row = strip (3).layout().send (0).getCentre();
    drag (strip (3), row, row.translated (30, 0));
    CHECK (session.revision() == revision + 1);
    CHECK (send (3, 4).has_value());
    CHECK (*send (1, 4) == Approx (-12.0).margin (0.01));
    CHECK (*send (2, 4) == Approx (-30.0).margin (0.01));
    CHECK_FALSE (send (5, 4).has_value());
}

TEST_CASE_METHOD (Edges, "tracks in a folded group aren't selected unseen", "[ui][mixer][groups]")
{
    run ("track.group('Pair', [t2, t3])");
    const int group = scene().track (2)->parent;
    selection().setTracks ({ 1, 2, 3 }, 2);
    mixer().setFolded (group, true);
    CHECK (selection().track() == group);
    CHECK (selection().tracks() == std::vector<int> { 1, group });

    selection().setTrack (1);
    click (strip (4), strip (4).layout().name.getCentre(), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    CHECK_FALSE (selection().hasTrack (2));
    CHECK (selection().hasTrack (group));
    CHECK (selection().hasTrack (4));
}

TEST_CASE_METHOD (Edges, "drums that are in view stay when they are grouped", "[ui][mixer][groups]")
{
    run ("sound.add('Clean Kick')\nsound.add('Break Snare')");
    REQUIRE (mixer().strip (6) != nullptr);
    run ("track.group('Drums', [t6, t7])");
    const int group = scene().track (6)->parent;
    REQUIRE (scene().track (group)->isDrums);
    CHECK_FALSE (mixer().isFolded (group));
    CHECK (mixer().strip (6) != nullptr);
}

TEST_CASE_METHOD (Edges, "Escape ends a swipe and a dragged insert until the button is pressed again", "[ui][mixer]")
{
    auto& s = strip (1);
    const auto mute = s.layout().toggles.getCentre().withX (s.layout().toggles.getX() + 6);
    s.mouseDown (event (s, mute, mute));
    CHECK (scene().track (1)->mute);
    CHECK (mixer().stepBack());
    s.mouseDrag (event (s, mute.translated (1, 0), mute));
    s.mouseUp (event (s, mute.translated (1, 0), mute));
    CHECK_FALSE (scene().track (1)->mute);
    click (s, mute);
    CHECK (scene().track (1)->mute);

    const auto from = s.layout().slot (0).getCentre(), to = s.layout().slot (1).getCentre().translated (0, 8);
    s.mouseDown (event (s, from, from));
    for (int i = 1; i <= 4; ++i) s.mouseDrag (event (s, from + (to - from) * i / 4, from));
    CHECK (mixer().stepBack());
    s.mouseDrag (event (s, to.translated (0, 1), from));
    s.mouseUp (event (s, to, from));
    CHECK (types (1) == std::vector<std::string> { "eq", "filter" });
}

TEST_CASE_METHOD (Edges, "leaving a level that wasn't typed changes nothing", "[ui][mixer]")
{
    run ("t1.vol = -6.34");
    const auto revision = session.revision();
    click (strip (1), strip (1).layout().level.getCentre());
    auto* editor = find<juce::TextEditor> (strip (1));
    REQUIRE (editor != nullptr);
    selection().setTrack (3);
    editor->onFocusLost();
    CHECK (session.revision() == revision);
    CHECK (selection().track() == 3);
}

TEST_CASE_METHOD (Edges, "width follows its Utility, and turns it on", "[ui][mixer][width]")
{
    run ("t2.width = 40%");
    const int utility = scene().devicesOn (2)[0].number;
    const auto name = toJuce (deviceRef (utility).toString());
    run ("device.move(" + name + ", on=t3)");
    CHECK (scene().track (2)->width == Approx (100.0));
    CHECK (scene().track (3)->width == Approx (40.0));

    run (name + ".active = off");
    CHECK (scene().track (3)->width == Approx (100.0));
    run ("t3.width = 60%");
    CHECK (scene().device (utility)->isActive);
    CHECK (types (3).size() == 1);
}

TEST_CASE_METHOD (Edges, "nothing is added behind a limiter on the master", "[ui][mixer][master]")
{
    run ("device.add(master, 'limiter')\ndevice.add(master, 'eq')");
    addMasteringChain (view->state(), loudnessTargets()[0]);
    CHECK (types (masterChannel) == std::vector<std::string> { "compressor", "tape", "limiter", "eq" });
    run ("master.width = 150%");
    CHECK (types (masterChannel) == std::vector<std::string> { "compressor", "tape", "utility", "limiter", "eq" });
}

TEST_CASE_METHOD (Edges, "matching loudness turns a limiter on instead of winding it up, and leaves an automated fader", "[ui][mixer][master]")
{
    run ("l = device.add(master, 'limiter')\nl.active = off");
    const Transport::Loudness quiet { -20.0f, -20.0f, 3.0f, -8.0f };
    matchLoudness (view->state(), loudnessTargets()[0], quiet.integrated);
    CHECK (limiterGain() == Approx (6.0).margin (0.05));
    CHECK (scene().devicesOn (masterChannel)[0].isActive);

    run ("automation.set(master.vol, '1=-10dB 9=-3dB')");
    const double fader = scene().masterVolume();
    matchLoudness (view->state(), loudnessTargets()[0], quiet.integrated);
    CHECK (limiterGain() == Approx (12.0).margin (0.05));
    CHECK (scene().masterVolume() == Approx (fader));
}
