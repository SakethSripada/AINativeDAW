#include "EngineFixture.h"
#include "SoundFixture.h"
#include "commands/Query.h"
#include "sampled/Packs.h"
#include "ui/devices/frame/PresetBar.h"
#include "ui/devices/DeviceActions.h"
#include "ui/modulation/Movement.h"
#include "ui/shell/HintBar.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using test::Sound;

namespace
{
std::string valueOf (Sound& s, const std::string& what)
{
    const auto text = commands::read (s.session, what, {});
    return text ? text->substr (text->find ('=') + 1) : text.error().message;
}

juce::String lastStep (Sound& s)
{
    const auto steps = s.session.stepsSince (0);
    REQUIRE_FALSE (steps.empty());
    return toJuce (steps.back().label);
}

/** What a component looks like after what it was told to repaint, and what it should look like. */
bool isDrawnAsItIs (juce::Component& c, const std::function<void()>& change)
{
    juce::Component parent;
    parent.setSize (c.getWidth(), c.getHeight());
    parent.addAndMakeVisible (c);
    c.setBufferedToImage (true);
    const auto picture = [&] { return parent.createComponentSnapshot (parent.getLocalBounds(), true, 1.0f); };
    picture();
    change();
    const auto shown = picture();
    c.repaint();
    const auto right = picture();

    for (int y = 0; y < shown.getHeight(); ++y)
        for (int x = 0; x < shown.getWidth(); ++x)
            if (shown.getPixelAt (x, y) != right.getPixelAt (x, y)) return false;
    return true;
}
}

TEST_CASE ("a fader shows where it was set while something moves it", "[ui][modulation][mixer]")
{
    Sound s ("a = track.add('A')\na.vol = -6dB\na.pan = 20\nl = mod.add(a, 'macro', name='Push')\nl.value = 100%\nmod.route(l, a.vol, -40%)\nmod.route(l, a.pan, 30%)\n"
             "g = mod.add(master, 'macro')\ng.value = 100%\nmod.route(g, master.vol, -30%)");
    auto* fader = s.session.project().volumeOf (trackRef (1));
    for (auto* p : { fader->volParam.get(), fader->panParam.get(), s.session.project().volumeOf ({ Kind::master, 0 })->volParam.get() })
        for (auto& source : modulation::modulatorsOf (*p)) source->updateParameterStreams (te::TimePosition());
    fader->volParam->updateToFollowCurve ({});
    fader->panParam->updateToFollowCurve ({});
    s.session.project().volumeOf ({ Kind::master, 0 })->volParam->updateToFollowCurve ({});

    // Without this the test would say nothing.
    REQUIRE (fader->volParam->getCurrentValue() != fader->volParam->getCurrentExplicitValue());

    REQUIRE (s.run ("a = track.add('B')").empty());            // the scene reads all tracks again
    CHECK (s.state().scene.track (1)->volume == Approx (-6.0).margin (0.01));
    CHECK (s.state().scene.track (1)->pan == Approx (20.0).margin (0.01));
    CHECK (s.state().scene.masterVolume() == Approx (0.0).margin (0.01));
    CHECK (valueOf (s, "t1.vol") == "-6dB");
    CHECK (valueOf (s, "t1.pan") == "20");
}

TEST_CASE ("after Escape a drag that is still held does nothing more", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\ng = device.add(a, 'delay')\nl = mod.add(a, 'lfo', name='Wobble')");
    const auto revision = s.session.revision();
    const auto escapeAndGoOn = [&] (juce::Component& from, juce::Point<int> start, juce::Point<int> to)
    {
        Sound::drag (from, start, to, juce::ModifierKeys::leftButtonModifier, false);
        CHECK (s.devices().stepBack());
        for (int i = 0; i < 3; ++i) from.mouseDrag (Sound::event (from, to + juce::Point<int> (0, i), start));
        from.mouseUp (Sound::event (from, to, start));
        CHECK (s.session.revision() == revision);
    };

    auto& chip = *s.pane().sound().chip (1);
    auto& knob = s.knob (1, "resonance");
    escapeAndGoOn (chip, { 4, 4 }, chip.getLocalPoint (&knob, knob.getLocalBounds().getCentre()));
    CHECK (s.pane().chosen() == nullptr);

    s.pane().choose (1);
    auto& header = *s.pane().chosen();
    escapeAndGoOn (header, { 40, 10 }, header.getLocalPoint (&s.knob (1, "resonance"), s.knob (1, "resonance").getLocalBounds().getCentre()));

    auto& panel = *s.devices().panel (1);
    escapeAndGoOn (panel, { panel.getWidth() / 2, 8 }, { 1200, 8 });

    // The next drag works as ever.
    auto& again = s.knob (1, "resonance");
    Sound::drag (chip, { 4, 4 }, chip.getLocalPoint (&again, again.getLocalBounds().getCentre()));
    CHECK (s.session.revision() == revision + 1);
}

TEST_CASE ("the first preset for a track suits its device and its name", "[ui][presets]")
{
    Sound s ("a = track.add('Kick')\ndevice.add(a, 'drum')");
    stepPreset (s.state(), s.state().scene.devicesOn (1).front().number, 1);
    CHECK (s.state().scene.devicesOn (1).front().type == "drum");
    const PresetShelf shelf;
    const auto loaded = [&] { return s.session.project().device (s.state().scene.devicesOn (1).front().number)->state[ids::presetName].toString().toStdString(); };
    REQUIRE (shelf.find ("drum", loaded()) >= 0);
    CHECK (shelf[shelf.find ("drum", loaded())].preset.category == "drum kick");

    const auto isInstrument = [] (auto& e) { return e.isInstrument; };
    CHECK (shelf[shelf.startFor ("sampler", "kick_dusty_01", isInstrument)].preset.category == "drum kick");
    CHECK (shelf[shelf.startFor ("drum", "Track 1", isInstrument)].preset.device == "drum");

    Sound other ("a = track.add('Snare')\ndevice.add(a, 'drum')");
    PresetPicker picker (other.state(), 1);
    CHECK (std::ranges::all_of (picker.shown(), [&] (int i) { return i < 0 || picker.presets()[i].preset.category.starts_with ("drum"); }));
}

TEST_CASE ("a saved preset is confirmed and becomes the name of the sound", "[ui][presets]")
{
    Sound s ("a = track.add('A')\nd = device.add(a, 'bass808', preset='Clean 808')\nd.drive = 6dB");
    juce::String said, problem;
    s.state().onDone = [&] (juce::String text) { said = text; };
    s.state().onProblem = [&] (juce::String text) { problem = text; };
    int failed = 0;

    savePreset (s.state(), 1, "Bad / name", [&] { ++failed; });
    CHECK (failed == 1);
    CHECK (problem.isNotEmpty());
    CHECK (said.isEmpty());

    savePreset (s.state(), 1, "My warm 808", [&] { ++failed; });
    CHECK (failed == 1);
    CHECK (said == "Saved the preset My warm 808");
    CHECK (s.session.project().device (1)->state[ids::presetName].toString() == "My warm 808");
    CHECK (lastStep (s) == "Save preset My warm 808");
    CHECK (PresetShelf().find ("bass808", "My warm 808") >= 0);
    for (auto& f : presets::userFolder().findChildFiles (juce::File::findFiles, true, "My warm 808*")) f.deleteFile();
}

TEST_CASE ("a message goes once it has been read, also while the pointer stays on one thing", "[ui]")
{
    juce::Component window;
    window.setSize (800, 600);
    HintBar bar (window);
    juce::uint32 now = 1000;
    bar.clock = [&] { return now; };
    const Hint knob { "Cutoff", { { "Drag", "Change" } } };

    bar.show (knob);
    bar.say ("It can't be done");
    now += 2000;
    bar.show (knob);
    CHECK (bar.said().isNotEmpty());
    now += 9000;
    bar.show (knob);
    CHECK (bar.said().isEmpty());

    bar.say ("It can't be done");
    now += 1000;
    bar.show ({ "Resonance", {} });
    CHECK (bar.said().isNotEmpty());
    now += 2500;
    bar.show (knob);
    CHECK (bar.said().isEmpty());
}

TEST_CASE ("a shorter chain of devices leaves no scroll bars that nothing needs", "[ui]")
{
    std::string script = "a = track.add('A')\nd = device.add(a, 'wavetable')\n";
    for (int i = 0; i < 6; ++i) script += "x" + std::to_string (i) + " = device.add(a, 'eq')\n";
    Sound s (script);
    auto* viewport = Sound::find<juce::Viewport> (s.devices());
    REQUIRE (viewport != nullptr);
    const int top = s.pane().getY();
    viewport->setViewPosition (100000, 0);
    REQUIRE (viewport->getViewPositionX() > 0);
    REQUIRE (viewport->getHorizontalScrollBar().isVisible());

    REQUIRE (s.run ("device.delete([d1, d2, d3, d4, d5, d6])").empty());
    CHECK (viewport->getViewPosition() == juce::Point<int>());
    CHECK_FALSE (viewport->getHorizontalScrollBar().isVisible());
    CHECK_FALSE (viewport->getVerticalScrollBar().isVisible());
    CHECK (s.pane().getY() == top);
}

TEST_CASE ("what was moved stays in view when its modulator opens", "[ui][modulation]")
{
    std::string script = "a = track.add('A')\n";
    for (int i = 0; i < 6; ++i) script += "x" + std::to_string (i) + " = device.add(a, 'filter')\n";
    Sound s (script);
    auto* viewport = Sound::find<juce::Viewport> (s.devices());
    const auto xOf = [&] (int device) { return s.devices().getLocalPoint (&s.knob (device, "resonance"), juce::Point<int>()).x; };
    viewport->setViewPosition (300, 0);

    int device = 0;
    for (int d = 1; d <= 6 && device == 0; ++d) if (xOf (d) > viewport->getX() + 500 && xOf (d) + 60 < viewport->getRight()) device = d;
    REQUIRE (device != 0);
    const int before = xOf (device);
    addModulator (s.state(), 1, modulation::Type::lfo, AutomationKey { deviceRef (device), "resonance" });
    REQUIRE (s.pane().chosen() != nullptr);
    CHECK (xOf (device) == before);

    // One at the left edge would be behind it, so that comes into view.
    s.pane().choose (0);
    viewport->setViewPosition (0, 0);
    addModulator (s.state(), 1, modulation::Type::lfo, AutomationKey { deviceRef (1), "resonance" });
    CHECK (xOf (1) >= viewport->getX());
    CHECK (xOf (1) < viewport->getRight() - 40);
}

TEST_CASE ("controls are drawn again when they are enabled or disabled", "[ui]")
{
    Dropdown key ("Key");
    key.setItems ({ { 1, "C minor" } });
    key.setSelected (1);
    key.setSize (120, 24);
    CHECK (isDrawnAsItIs (key, [&] { key.setEnabled (false); }));
    CHECK (isDrawnAsItIs (key, [&] { key.setEnabled (true); }));

    Segmented mode ("Mode", { { Icon::none, "One" }, { Icon::none, "Two" } });
    mode.setSize (mode.idealWidth(), 24);
    CHECK (isDrawnAsItIs (mode, [&] { mode.setEnabled (false); }));

    Knob knob (ValueSpec::level ("Level"), Knob::Size::normal);
    knob.setSize (40, 40);
    CHECK (isDrawnAsItIs (knob, [&] { knob.setEnabled (false); }));
}

TEST_CASE ("the history and the lists call modulators and what they move by name", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nl = mod.add(a, 'lfo', name='Wobble')\nm = mod.add(a, 'macro', name='Brightness')");
    const AutomationKey resonance { deviceRef (1), "resonance" };
    routeTo (s.state(), 1, resonance);
    CHECK (lastStep (s) == "Move Filter, Resonance with Wobble");
    stopMoving (s.state(), 1, resonance);
    CHECK (lastStep (s) == "Stop Wobble moving Filter, Resonance");
    CHECK (Workspace::labelFor ("clip.delete") == "Delete clip");

    auto& project = s.session.project();
    CHECK (automationName (project, { modulatorRef (2), "value" }) == "Brightness");
    CHECK (automationName (project, { modulatorRef (1), "phase" }) == "Wobble, Phase");
    CHECK (s.pane().sound().macro (2)->face().hintAt ({}, {}).subject.startsWith ("Brightness"));

    REQUIRE (s.run ("mod.route(m1, m2.value, 20%)").empty());
    const auto problem = s.run ("mod.route(m2, m1.phase, 20%)");
    CHECK (problem.find ("Wobble (m1)") != std::string::npos);
    CHECK (problem.find ("Brightness (m2)") != std::string::npos);
}

TEST_CASE ("the ring of a step modulator goes as far as its steps", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nf.resonance = 20%\nl = mod.add(a, 'steps')\nl.values = '0 50 100'\nmod.route(l, f.resonance, 40%)\nmod.add(a, 'steps')");
    CHECK (reachOf (*findModulator (s.state(), 1)) == juce::Range<float> (0.0f, 1.0f));
    CHECK (reachOf (*findModulator (s.state(), 2)).isEmpty());
    const auto moved = Sound::find<Knob> (s.knob (1, "resonance"))->getMovement();
    REQUIRE (moved);
    CHECK (moved->from == Approx (0.2).margin (0.01));
    CHECK (moved->to == Approx (0.6).margin (0.01));

    REQUIRE (s.run ("m1.values = '40 80'").empty());
    CHECK (reachOf (*findModulator (s.state(), 1)) == juce::Range<float> (0.4f, 0.8f));
    REQUIRE (s.run ("m1.start = Note").empty());
    CHECK (reachOf (*findModulator (s.state(), 1)) == juce::Range<float> (0.0f, 0.8f));     // it waits at 0
}

TEST_CASE ("the first key down after a search plays what it selected", "[ui][presets]")
{
    Sound s ("a = track.add('A')\nd = device.add(a, 'wavetable')");
    std::vector<std::string> heard;
    s.state().onAudition = [&] (const presets::Preset* p) { if (p != nullptr) heard.push_back (p->name); };
    PresetPicker picker (s.state(), 1);
    picker.searchFor ("bell");
    const auto first = picker.presets()[picker.selected()].name.toStdString();
    CHECK (heard.empty());
    picker.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    REQUIRE (heard.size() == 1);
    CHECK (heard.back() == first);
    picker.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    REQUIRE (heard.size() == 2);
    CHECK (heard.back() != first);

    // Words that nothing has together still lead somewhere, and the list says so.
    picker.searchFor ("warm sub zither");
    REQUIRE (picker.selected() >= 0);
    CHECK (picker.shown().front() == -1);
}

TEST_CASE ("a preset replaces the instrument it was chosen for, and leaves the others", "[ui][presets]")
{
    Sound s ("a = track.add('A')\ndevice.add(a, 'bass808')\ndevice.add(a, 'drum')");
    const PresetShelf shelf;
    REQUIRE (usePreset (s.state(), 2, shelf[shelf.find ("wavetable", "Pure Sub")]));
    const auto& devices = s.state().scene.devicesOn (1);
    CHECK (std::ranges::any_of (devices, [] (auto& d) { return d.number == 1 && d.type == "bass808"; }));
    CHECK (std::ranges::none_of (devices, [] (auto& d) { return d.type == "drum"; }));
    CHECK (std::ranges::any_of (devices, [] (auto& d) { return d.type == "wavetable"; }));
}
