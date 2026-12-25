#include "MixerShots.h"
#include "engine/MixAnalysis.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/TrackActions.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
/** Tracks 1 to 3 with two effects on the first, and 4, a return. */
struct Strips : UiFixture
{
    Strips() : UiFixture (R"(a = track.add('Bass')
b = track.add('Keys')
c = track.add('Voice')
r = track.add('Room')
device.add(a, 'eq')
device.add(a, 'compressor')
send.add(a, to=r, level=-12)
send.add(b, to=r, level=-20))")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->views().open (View::mixer);
    }

    MixerView& mixer()                          { return dynamic_cast<MixerView&> (*view->views().pane (View::mixer)); }
    MixerStrip& strip (int channel)             { return *mixer().strip (channel); }
    Scene& scene()                              { return view->state().scene; }
    Fader& fader (int channel)                  { return *find<Fader> (strip (channel)); }

    void run (const juce::String& script)
    {
        const auto done = session.run (script.toStdString(), {});
        if (! done) FAIL (done.error().message);
    }

    double sendOf (int track)
    {
        for (auto& s : scene().track (track)->sends) if (s.to == 4) return s.level;
        return -1000.0;
    }

    std::vector<std::string> types (int channel)
    {
        std::vector<std::string> list;
        for (auto& d : scene().devicesOn (channel)) list.push_back (d.type);
        return list;
    }
};
}

TEST_CASE ("a strip has the rows in use, a plus above them, and leaves the rest to the fader", "[ui][mixer][layout]")
{
    const auto at = [] (int height, StripRows rows) { return StripLayout ({ 0, 0, 72, height }, StripWidth::normal, rows); };

    // Tall enough for everything: exactly what is used.
    const auto tall = at (900, { .slots = 3, .sends = 2 });
    CHECK (tall.visibleSlots == 3);
    CHECK (tall.visibleSends == 2);
    CHECK (tall.fader.getHeight() > 600);

    // The plus stays where it is, however many there are.
    for (int slots : { 0, 1, 4, 12 }) CHECK (at (900, { .slots = slots, .sends = 2 }).addSlot == tall.addSlot);

    // Docked as usual the fader keeps a length that it can be set by.
    for (int height : { 280, 310, 340, 400 })
    {
        const auto l = at (height, { .slots = 8, .sends = 4 });
        INFO (height);
        CHECK (l.fader.getHeight() >= 100);
        CHECK (l.visibleSlots >= 1);
        CHECK (l.output.getBottom() <= height);
        CHECK (l.sends.getBottom() <= l.pan.getY());
        if (! l.addSend.isEmpty()) CHECK (l.slots.getBottom() <= l.addSend.getY());
    }

    // What is hidden goes to the fader as well.
    StripRows without { .slots = 3, .sends = 2 };
    without.hasInserts = without.hasSends = false;
    const auto bare = at (900, without);
    CHECK (bare.addSlot.isEmpty());
    CHECK (bare.sends.isEmpty());
    CHECK (bare.fader.getHeight() == tall.fader.getHeight() + 2 * (StripLayout::addHeight + StripLayout::sectionGap) + 3 * StripLayout::slotStep + 2 * StripLayout::sendStep);
}

TEST_CASE ("what the mixer shows is kept as words", "[ui][mixer]")
{
    CHECK (MixerChoices().toText().isEmpty());
    MixerChoices c;
    c.width = StripWidth::wide;
    c.showsSends = false;
    c.turnsWidth = true;
    c.target = 2;
    CHECK (MixerChoices::fromText (c.toText()) == c);
    CHECK (MixerChoices::fromText ("something newer") == MixerChoices());
}

TEST_CASE_METHOD (Strips, "choosing sections and widths changes every strip and is reported", "[ui][mixer]")
{
    juce::String kept;
    mixer().onChoices = [&] (const MixerChoices& c) { kept = c.toText(); };
    const int before = fader (1).getHeight();

    for (auto* child : mixer().getChildren())
        if (auto* button = dynamic_cast<Button*> (child); button != nullptr && button->getName() == "Show sends") button->onClick();

    CHECK (kept == "noSends");
    CHECK (fader (1).getHeight() > before);
    CHECK (strip (2).layout().sends.isEmpty());
}

TEST_CASE_METHOD (Strips, "the plus of a strip stays under the pointer while effects are added", "[ui][mixer]")
{
    const auto place = strip (1).layout().addSlot;
    for (int i = 0; i < 4; ++i)
    {
        run ("device.add(t1, 'filter')");
        CHECK (strip (1).layout().addSlot == place);
        CHECK (strip (2).layout().addSlot == place);
    }
}

TEST_CASE_METHOD (Strips, "a folded group is one strip, and its tracks come out when they are asked for", "[ui][mixer][groups]")
{
    run ("g = track.group('Low', [t1, t2])");
    REQUIRE (mixer().strip (1) != nullptr);
    auto& group = strip (5);
    const auto name = group.layout().name;
    click (group, { name.getRight() - 6, name.getCentreY() });
    CHECK (mixer().isFolded (5));
    CHECK (mixer().strip (1) == nullptr);
    CHECK (mixer().strip (3) != nullptr);

    // Selecting one elsewhere leaves the group folded; going to it opens the group.
    view->state().selectTrack (1);
    CHECK (mixer().strip (1) == nullptr);
    view->state().open ({ .view = View::mixer, .track = 1 });
    CHECK (mixer().strip (1) != nullptr);
}

TEST_CASE_METHOD (Strips, "a group of drums begins folded, and stays open once it was opened", "[ui][mixer][groups]")
{
    run ("k = sound.add('Clean Kick')\ntrack.group('Drums', [k])");
    const int group = scene().trackList().back().parent != 0 ? scene().trackList().back().parent : scene().trackList().back().number;
    REQUIRE (scene().track (group)->isDrums);
    CHECK (mixer().isFolded (group));
    mixer().setFolded (group, false);
    run ("t2.mute = on");
    CHECK_FALSE (mixer().isFolded (group));
}

TEST_CASE_METHOD (Strips, "sends of selected strips move together, and new ones begin together", "[ui][mixer][sends]")
{
    view->state().selection.setTracks ({ 1, 2 }, 1);
    auto revision = session.revision();
    const auto row = strip (1).layout().send (0).getCentre();
    drag (strip (1), row, row.translated (10, 0));
    CHECK (session.revision() == revision + 1);
    CHECK (sendOf (1) > -12.0);
    CHECK (sendOf (2) - -20.0 == Approx (sendOf (1) - -12.0).margin (0.05));
    CHECK (view->state().selection.tracks().size() == 2);       // still selected
    REQUIRE (session.undo());
    CHECK (sendOf (2) == Approx (-20.0).margin (0.01));

    run ("x = track.add('More')");
    view->state().selection.setTracks ({ 3, 5 }, 3);
    revision = session.revision();
    drag (strip (3), row, row.translated (30, 0));
    CHECK (session.revision() == revision + 1);
    CHECK (sendOf (3) > -60.0);
    CHECK (sendOf (5) == Approx (sendOf (3)).margin (0.01));
}

TEST_CASE_METHOD (Strips, "faders can set the sends to one return", "[ui][mixer][sends]")
{
    mixer().setSendOnFaders (4);
    CHECK (fader (1).getValue() == Approx (-12.0).margin (0.01));
    CHECK (fader (3).getValue() == Approx (-100.0));
    CHECK_FALSE (fader (4).isEnabled());

    drag (fader (1), { 10, 60 }, { 10, 90 });
    CHECK (sendOf (1) < -12.5);
    CHECK (scene().track (1)->volume == Approx (0.0).margin (0.001));

    CHECK (mixer().stepBack());
    CHECK (mixer().sendOnFaders() == 0);
    CHECK (fader (1).getValue() == Approx (0.0).margin (0.001));

    // The return may go while its sends are shown.
    mixer().setSendOnFaders (4);
    run ("track.delete(t4)");
    CHECK (mixer().sendOnFaders() == 0);
}

TEST_CASE_METHOD (Strips, "a return with its effect and the sends to it are one step", "[ui][mixer][sends]")
{
    const auto revision = session.revision();
    run (MixerStrip::returnScript ({ 1, 3 }, "Delay", "delay"));
    CHECK (session.revision() == revision + 1);
    const auto& added = scene().trackList().back();
    CHECK (added.name == "Delay");
    CHECK (types (added.number) == std::vector<std::string> { "delay" });
    CHECK (scene().track (3)->sends.back().to == added.number);
    CHECK (scene().track (1)->sends.size() == 2);
}

TEST_CASE_METHOD (Strips, "a reverb or an echo on a return starts fully wet, with a preset too, and elsewhere as usual", "[ui][mixer][sends]")
{
    run ("bus = track.add('Bus')\nsend.add(t1, to=bus, level=-12)");
    const int bus = scene().trackList().back().number;
    const auto on = "t" + juce::String (bus);
    run ("device.add(" + on + ", 'reverb')\ndevice.add(" + on + ", 'delay')\ndevice.add(" + on + ", 'graindelay')\ndevice.add(" + on + ", 'convolution')\n"
         "device.add(" + on + ", 'reverb', preset='Big Drum Room')\ndevice.add(" + on + ", 'saturator')");
    const auto& chain = scene().devicesOn (bus);
    REQUIRE (chain.size() == 6);
    for (std::size_t i = 0; i < 5; ++i) { INFO (chain[i].type); CHECK (ShownDevice (view->state(), chain[i].number).value ("mix") == 100.0f); }

    run ("device.add(t3, 'reverb')");
    CHECK (ShownDevice (view->state(), scene().devicesOn (3)[0].number).value ("mix") == 20.0f);
}

TEST_CASE_METHOD (Strips, "the width of a strip is a Utility that the first turn adds", "[ui][mixer][width]")
{
    MixerChoices c;
    c.width = StripWidth::wide;
    mixer().setChoices (c);
    std::vector<Knob*> knobs;
    for (auto* child : strip (3).getChildren()) if (auto* k = dynamic_cast<Knob*> (child); k != nullptr && k->isVisible()) knobs.push_back (k);
    REQUIRE (knobs.size() == 2);

    const auto revision = session.revision();
    drag (*knobs[1], { 13, 14 }, { 13, -20 });
    CHECK (session.revision() == revision + 1);
    CHECK (scene().track (3)->width > 105.0);
    CHECK (types (3) == std::vector<std::string> { "utility" });
    drag (*knobs[1], { 13, 14 }, { 13, 60 });
    CHECK (types (3).size() == 1);                      // the same one again
    CHECK (scene().track (3)->width < 100.0);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (types (3).empty());

    run ("t2.width = 100%");
    CHECK (types (2).empty());                          // nothing to change
    CHECK_FALSE (session.run ("t2.width = 300%", {}));
}

TEST_CASE_METHOD (Strips, "a double click on a fader goes to 0 dB, a click on its number asks for one", "[ui][mixer]")
{
    run ("t1.vol = -9");
    fader (1).mouseDoubleClick (event (fader (1), { 10, 60 }, { 10, 60 }));
    CHECK (scene().track (1)->volume == Approx (0.0).margin (0.001));

    REQUIRE (find<juce::TextEditor> (strip (1)) == nullptr);
    click (strip (1), strip (1).layout().level.getCentre());
    auto* editor = find<juce::TextEditor> (strip (1));
    REQUIRE (editor != nullptr);
    editor->setText ("-7.5");
    editor->onReturnKey();
    CHECK (scene().track (1)->volume == Approx (-7.5).margin (0.01));
}

TEST_CASE_METHOD (Strips, "a color goes to every selected track in one step", "[ui][mixer]")
{
    view->state().selection.setTracks ({ 1, 3 }, 1);
    const auto revision = session.revision();
    trackactions::set (view->state(), trackactions::chosen (view->state(), 3), "color", "'#123456'", "Color tracks");
    CHECK (session.revision() == revision + 1);
    CHECK (scene().track (1)->color == juce::Colour (0xff123456));
    CHECK (scene().track (3)->color == juce::Colour (0xff123456));
    CHECK (scene().track (2)->color != juce::Colour (0xff123456));
}

TEST_CASE_METHOD (Strips, "a slot knows what its device listens to, and shows how much it turns down", "[ui][mixer][inserts]")
{
    const int compressor = scene().devicesOn (1)[1].number;
    CHECK (scene().devicesOn (1)[1].canListen);
    run (toJuce (deviceRef (compressor).toString()) + ".sidechain = t3");
    CHECK (scene().device (compressor)->listensTo == 3);

    auto& s = strip (1);
    const auto picture = [&] { return s.createComponentSnapshot (s.layout().slot (1)); };
    const auto before = picture();
    run (toJuce (deviceRef (compressor).toString()) + ".threshold = -40dB");
    test::MixerShots::turnDown (view->state());
    s.showLevels();
    const auto after = picture();
    int changed = 0;
    for (int x = 0; x < before.getWidth(); ++x) changed += before.getPixelAt (x, before.getHeight() - 2) != after.getPixelAt (x, before.getHeight() - 2);
    CHECK (changed > 5);
}

TEST_CASE_METHOD (Strips, "the clip light stays on through stopping and playing until it is clicked", "[ui][mixer]")
{
    auto& levels = view->state().levels;
    levels.hear (1, { 1.0f, -3.0f }, 1.0);
    transport.play();
    levels.frame (2.0);
    transport.stop();
    levels.frame (3.0);
    CHECK (levels.track (1).hasClipped);
    click (strip (1), strip (1).layout().peak.getCentre());
    CHECK_FALSE (levels.track (1).hasClipped);
}

TEST_CASE_METHOD (Strips, "peaks of the output from before a change of the master's level are forgotten", "[ui][mixer][master]")
{
    auto& s = view->state();
    s.levels.hear (masterChannel, { 3.0f, 3.0f }, 1.0);
    frame();
    CHECK (s.levels.master().hasClipped);
    run ("master.vol = -6");
    frame();
    CHECK_FALSE (s.levels.master().hasClipped);
    CHECK (s.levels.master().highest < -90.0f);
}

TEST_CASE_METHOD (Strips, "a mastering chain is one step, keeps what is there and lands on the target", "[ui][mixer][master]")
{
    // Dense enough to be a song, and too quiet.
    run ("d = device.add(t2, 'wavetable'); clip.add(t2, at=1, len=8bar, notes='C3@1:4 G3@1:4 E4@1:4')\n"
         "k = device.add(t1, 'bass808'); clip.add(t1, at=1, len=8bar, notes='C2@1:1 C2@2:1 C2@3:1 C2@4:1')\n"
         "t1.vol = -10; t2.vol = -14\ndevice.add(master, 'compressor')");
    const auto& target = loudnessTargets()[0];
    const auto revision = session.revision();
    addMasteringChain (view->state(), target);
    CHECK (session.revision() == revision + 1);
    CHECK (types (masterChannel) == std::vector<std::string> { "eq", "compressor", "tape", "limiter" });
    CHECK (masteringScript (scene(), target).isEmpty());

    const auto measured = [&]
    {
        const auto bar = session.project().ticksPerBar();
        auto analysis = MixAnalysis::create (session.project(), { bar, 7 * bar });
        REQUIRE (analysis);
        const auto report = (*analysis)->runNow();
        REQUIRE (report);
        return Transport::Loudness { report->loudestShortTerm, report->loudness, report->range, report->truePeak };
    };

    const auto before = measured();
    INFO (before.integrated);
    juce::String done;
    view->state().onDone = [&] (juce::String text) { done = text; };
    matchLoudness (view->state(), target, before.integrated);
    CHECK (done.contains (before.integrated < target.loudness ? "dB louder" : "dB quieter"));
    const auto after = measured();
    CHECK (after.integrated == Approx (target.loudness).margin (1.0));
    CHECK (after.truePeak <= target.truePeak + 0.1f);

    // Too loud, it comes down as well, by the fader once the limiter does nothing more.
    matchLoudness (view->state(), loudnessTargets()[3], after.integrated);
    CHECK (measured().integrated == Approx (-23.0).margin (1.0));
}

TEST_CASE_METHOD (Strips, "the master shows all of its devices, and the loudness stays in place beside its fader", "[ui][mixer]")
{
    view->setSize (1500, 900);
    auto& panel = *find<MasterPanel> (mixer());
    const auto place = panel.getBounds();
    CHECK (place.getHeight() == MasterPanel::height);

    addMasteringChain (view->state(), loudnessTargets().front());
    const auto l = strip (masterChannel).layout();
    CHECK (l.visibleSlots == (int) scene().devicesOn (masterChannel).size());
    CHECK (panel.getBounds() == place);
    CHECK (l.slots.getBottom() + strip (masterChannel).getY() < place.getY());
    CHECK (l.fader.getY() == strip (1).layout().fader.getY());
}
