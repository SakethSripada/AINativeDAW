#include "EngineFixture.h"
#include "UiFixture.h"
#include "commands/Properties.h"
#include "sampled/Packs.h"
#include "ui/browser/PresetPicker.h"
#include "ui/devices/DevicesView.h"
#include "ui/devices/sampled/InstrumentView.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
/** The devices of a track, with what moves them in front. */
struct Sound : test::UiFixture
{
    explicit Sound (const std::string& script) : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setVisible (true);
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->editors().show (Editor::devices);
        frame();
    }

    DevicesView& devices()          { return dynamic_cast<DevicesView&> (*view->editors().currentPane()); }
    ModulationPane& pane()          { return devices().modulation(); }
    Workspace& state()              { return view->state(); }

    void frame()
    {
        pane().refresh();
        for (auto& d : state().scene.devicesOn (1)) if (auto* p = devices().panel (d.number)) p->refresh();
    }

    te::AutomatableParameter& parameter (int device, const std::string& id)
    {
        const auto property = commands::findProperty (session.project(), deviceRef (device), id);
        REQUIRE (property);
        return *commands::parameterOf (session.project(), deviceRef (device), *property);
    }

    float base (int device, const std::string& id)      { return parameter (device, id).getCurrentBaseValue(); }

    std::string run (const std::string& script)
    {
        const auto done = session.run (script, {});
        return done ? std::string() : done.error().message;
    }

    ParameterKnob& knob (int device, const std::string& id)
    {
        for (auto* k : knobsIn (*devices().panel (device)))
            if (const auto key = k->modulationKey(); key && key->property == id) return *k;
        FAIL ("no knob for " << id);
        std::abort();
    }

    static std::vector<ParameterKnob*> knobsIn (juce::Component& c)
    {
        std::vector<ParameterKnob*> all;
        for (auto* child : c.getChildren())
        {
            if (auto* k = dynamic_cast<ParameterKnob*> (child)) all.push_back (k);
            for (auto* k : knobsIn (*child)) all.push_back (k);
        }
        return all;
    }
};
}

TEST_CASE ("a knob stays at the value that was set while something moves it, and shows how far", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nf.resonance = 40%\nl = mod.add(a, 'macro', name='Push')\nl.value = 100%\nmod.route(l, f.resonance, 30%)");
    auto& knob = s.knob (1, "resonance");
    auto& face = *Sound::find<Knob> (knob);
    CHECK (face.getValue() == Approx (40).margin (0.1));

    const auto moved = face.getMovement();
    REQUIRE (moved);
    CHECK (std::min (moved->from, moved->to) == Approx (0.4).margin (0.01));
    CHECK (std::max (moved->from, moved->to) == Approx (0.7).margin (0.01));
    CHECK_FALSE (face.isAutomated());

    REQUIRE (s.run ("automation.set(d1.resonance, '1=20% 5=80%')").empty());
    s.frame();
    CHECK (face.isAutomated());

    const auto routed = s.run ("mod.clear(m1, d1.resonance)");
    INFO (routed);
    REQUIRE (routed.empty());
    s.frame();
    CHECK_FALSE (face.getMovement());
}

TEST_CASE ("a source dropped on a knob moves it, as one undo step", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nl = mod.add(a, 'lfo', name='Wobble')");
    auto& chip = *s.pane().sound().chip (1);
    auto& knob = s.knob (1, "resonance");
    const auto to = chip.getLocalPoint (&knob, knob.getLocalBounds().getCentre());
    const auto before = s.session.revision();

    Sound::drag (chip, { 4, 4 }, to);
    CHECK (s.session.revision() == before + 1);
    auto& resonance = s.parameter (1, "resonance");
    CHECK (isMoved (&resonance));
    REQUIRE (s.session.undo());
    CHECK_FALSE (isMoved (&resonance));

    // Beside every knob nothing happens, and neither does it after Escape.
    s.pane().choose (0);
    const auto after = s.session.revision();
    Sound::drag (chip, { 4, 4 }, { 4, -400 });
    CHECK (s.session.revision() == after);
    Sound::drag (chip, { 4, 4 }, to, juce::ModifierKeys::leftButtonModifier, false);
    CHECK (s.devices().stepBack());
    chip.mouseUp (Sound::event (chip, to, { 4, 4 }));
    CHECK (s.session.revision() == after);
    CHECK (s.pane().chosen() == nullptr);               // a drag doesn't open anything
}

TEST_CASE ("a macro moves everything it is connected to and ends as one undo step", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nd = device.add(a, 'saturator')\nm = mod.add(a, 'macro', name='Push')\nm.value = 0%\nmod.route(m, f.resonance, 50%)\nmod.route(m, d.mix, -40%)");
    auto* macro = s.pane().sound().macro (1);
    REQUIRE (macro != nullptr);
    CHECK (macro->handle().name() == "Push");
    CHECK (macro->face().getWidth() >= 50);

    const auto before = s.session.revision();
    const float resonance = s.base (1, "resonance"), mix = s.base (2, "mix");
    Sound::drag (macro->face(), { 25, 25 }, { 25, -400 });
    s.frame();
    CHECK (macro->face().getValue() == Approx (100).margin (0.5));
    CHECK (s.session.revision() == before + 1);

    // The ring of each target ends where the macro has taken it, and what was set is untouched.
    CHECK (s.base (1, "resonance") == Approx (resonance));
    CHECK (s.base (2, "mix") == Approx (mix));
    const auto moved = Sound::find<Knob> (s.knob (1, "resonance"))->getMovement();
    REQUIRE (moved);
    CHECK (std::abs (moved->to - moved->from) == Approx (0.5).margin (0.02));

    REQUIRE (s.session.undo());
    s.frame();
    CHECK (macro->face().getValue() == Approx (0.0).margin (0.01));
}

TEST_CASE ("modulators are added, edited and removed next to the devices", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')");
    CHECK (modulatorsOn (s.state(), 1).empty());
    addModulator (s.state(), 1, modulation::Type::lfo, AutomationKey { deviceRef (1), "resonance" });
    REQUIRE (modulatorsOn (s.state(), 1).size() == 1);
    CHECK (isMoved (&s.parameter (1, "resonance")));
    REQUIRE (s.pane().chosen() != nullptr);             // it opens at once
    CHECK (s.pane().chosen()->getWidth() > 100);
    CHECK (s.pane().chosen()->targets().count() == 1);
    REQUIRE (s.session.undo());
    CHECK (modulatorsOn (s.state(), 1).empty());        // with its route, in one step
    CHECK (s.pane().chosen() == nullptr);

    for (auto type : { modulation::Type::macro, modulation::Type::steps, modulation::Type::envelope, modulation::Type::follower, modulation::Type::random, modulation::Type::notes })
    {
        addModulator (s.state(), 1, type);
        s.frame();
        REQUIRE (s.pane().chosen() != nullptr);
        CHECK_FALSE (s.pane().chosen()->getBounds().isEmpty());
        CHECK (s.pane().chosen()->targets().count() == 0);
    }

    const int count = (int) modulatorsOn (s.state(), 1).size();
    const int last = s.pane().chosen()->number;
    REQUIRE (s.run ("mod.delete(" + modulatorRef (last).toString() + ")").empty());
    CHECK ((int) modulatorsOn (s.state(), 1).size() == count - 1);
    CHECK (s.pane().chosen() == nullptr);
    CHECK (s.pane().sound().chip (last) == nullptr);
}

TEST_CASE ("a modulator leaves the devices room in a narrow window", "[ui][modulation]")
{
    Sound s ("a = track.add('A')\nf = device.add(a, 'filter')\nl = mod.add(a, 'lfo')");
    s.pane().choose (1);
    const int wide = s.pane().getWidth();
    s.view->setSize (1000, 700);
    CHECK (s.pane().getWidth() < wide);
    CHECK (s.devices().getWidth() - s.pane().getRight() > 300);
}

//==============================================================================
TEST_CASE ("presets are sorted into categories with counts, and none is lost", "[ui][presets]")
{
    const PresetShelf shelf;
    REQUIRE (shelf.entries().size() > 400);
    std::set<int> seen;
    for (auto& c : shelf.categories())
    {
        const auto all = c.all();
        CHECK ((int) all.size() == c.count);
        CHECK_FALSE (all.empty());
        if (c.id != PresetShelf::own) for (int i : all) CHECK (seen.insert (i).second);
    }
    for (std::size_t i = 0; i < shelf.entries().size(); ++i)
        if (shelf.entries()[i].preset.isFactory) CHECK (seen.contains ((int) i));

    const auto found = shelf.search ("dark pad");
    REQUIRE_FALSE (found.empty());
    CHECK (shelf[found.front()].name == "Dark Pad");

    const auto isInstrument = [] (auto& e) { return e.isInstrument; };
    const int first = shelf.find ("bass808", "Clean 808");
    REQUIRE (first >= 0);
    const int next = shelf.beside (first, 1, isInstrument);
    REQUIRE (next >= 0);
    CHECK (next != first);
    CHECK (shelf[next].missing.isEmpty());
    CHECK (shelf.beside (next, -1, isInstrument) == first);
}

TEST_CASE ("the list of presets is heard with the arrow keys and leaves the project alone", "[ui][presets]")
{
    Sound s ("a = track.add('A')\nd = device.add(a, 'wavetable', preset='Glass Bell')");
    std::vector<std::string> heard;
    s.state().onAudition = [&] (const presets::Preset* p) { if (p != nullptr) heard.push_back (p->name); };
    const auto revision = s.session.revision();
    const auto before = s.session.project().edit().state.toXmlString();

    {
        PresetPicker picker (s.state(), 1);
        bool isClosed = false;
        picker.onClose = [&] { isClosed = true; };
        REQUIRE (picker.selected() >= 0);
        CHECK (picker.presets()[picker.selected()].name == "Glass Bell");       // opens where one is
        REQUIRE (picker.categories().size() > 8);
        CHECK (picker.categories().front().first == "All");

        picker.chooseCategory ("bass");
        const auto rows = picker.shown();
        CHECK (std::ranges::count (rows, -1) > 2);              // headings
        const juce::KeyPress down (juce::KeyPress::downKey), up (juce::KeyPress::upKey);
        for (int i = 0; i < 3; ++i) CHECK (picker.keyPressed (down));
        CHECK (picker.keyPressed (up));
        REQUIRE (heard.size() == 4);
        CHECK (heard[3] == heard[1]);
        CHECK (heard[0] != heard[1]);

        // The keys go through categories too, and a search looks in all of them.
        CHECK (picker.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
        CHECK (picker.shown() != rows);
        picker.searchFor ("clean 808");
        REQUIRE (picker.selected() >= 0);
        CHECK (picker.presets()[picker.selected()].name == "Clean 808");
        CHECK (s.session.revision() == revision);
        CHECK (s.session.project().edit().state.toXmlString() == before);

        picker.useSelected();
        CHECK (isClosed);
    }

    CHECK (s.session.revision() == revision + 1);
    CHECK (s.state().scene.devicesOn (1).front().type == "bass808");
    REQUIRE (s.session.undo());
    CHECK (s.state().scene.devicesOn (1).front().type == "wavetable");
}

TEST_CASE ("an effect is only offered its own presets", "[ui][presets]")
{
    Sound s ("a = track.add('A')\nd = device.add(a, 'reverb')");
    PresetPicker picker (s.state(), 1);
    int count = 0;
    for (int i : picker.shown()) if (i >= 0) { CHECK (picker.presets()[i].preset.device == "reverb"); ++count; }
    CHECK (count == picker.categories().front().second);
}

TEST_CASE ("a sound that starts with note effects is one sound in the list and beside its name", "[ui][presets][noteeffect]")
{
    Sound s ("a = track.add('A')\npreset.use(a, 'Neon Runner')");
    REQUIRE (s.state().scene.devicesOn (1).size() == 3);
    const PresetShelf shelf;
    CHECK (shelf[shelf.find ("wavetable", "Neon Runner")].isInstrument);

    // Its macro moves the arpeggiator, whose knob shows that.
    CHECK (Sound::find<Knob> (s.knob (1, "gate"))->getMovement());

    {
        PresetPicker picker (s.state(), 2);
        REQUIRE (picker.selected() >= 0);
        CHECK (picker.presets()[picker.selected()].name == "Neon Runner");
    }

    // The arpeggiator is offered patterns, and one of them leaves the instrument.
    {
        PresetPicker picker (s.state(), 1);
        for (int i : picker.shown()) if (i >= 0) CHECK_FALSE (picker.presets()[i].isInstrument);
        REQUIRE (usePreset (s.state(), 1, picker.presets()[picker.presets().find ("arp", "Gallop")]));
        CHECK (s.state().scene.devicesOn (1).size() == 3);
    }

    // The next sound takes away all that this one brought, also when it is for the same instrument.
    REQUIRE (usePreset (s.state(), 2, shelf[shelf.find ("wavetable", "Pure Sub")]));
    CHECK (s.state().scene.devicesOn (1).front().type == "wavetable");
    CHECK (modulatorsOn (s.state(), 1).size() <= 4);
}

TEST_CASE ("every device that came last has its presets and settings in the interface", "[ui][presets]")
{
    const PresetShelf shelf;
    REQUIRE (shelf.category ("notes") != nullptr);
    CHECK (shelf.category ("notes")->count > 40);
    CHECK (shelf.category ("notes")->isEffect);
    REQUIRE (shelf.category ("voice") != nullptr);
    CHECK (shelf.category ("voice")->count >= 36);

    for (std::string type : { "arp", "chord", "scale", "humanise", "noteecho", "tune", "harmony", "vocoder" })
    {
        INFO (type);
        Sound s ("a = track.add('A')\nd = device.add(a, '" + type + "')");
        CHECK (PresetPicker (s.state(), 1).categories().front().second >= 10);

        const auto targets = targetsIn (*s.devices().panel (1));
        REQUIRE_FALSE (targets.empty());
        for (auto& t : targets) CHECK (t.key.ref == deviceRef (1));

        // A route to the first knob shows on it, and its value stays.
        const auto id = targets.front().key.property;
        const float before = s.base (1, id);
        const auto problem = s.run ("m = mod.add(t1, macro)\nmod.route(m, d1." + id + ", 30%)\nm.value = 50%");
        INFO (problem);
        REQUIRE (problem.empty());
        s.frame();
        CHECK (isMoved (&s.parameter (1, id)));
        CHECK (s.base (1, id) == Approx (before));
    }
}

TEST_CASE ("the arrows beside a preset's name load the next one, which is heard if the song stands still", "[ui][presets]")
{
    Sound s ("a = track.add('A')\nd = device.add(a, 'bass808', preset='Clean 808')");
    std::string heard;
    s.state().onAudition = [&] (const presets::Preset* p) { heard = p != nullptr ? p->name : ""; };
    const auto revision = s.session.revision();
    s.pane().sound().stepPreset (1);
    CHECK (s.session.revision() == revision + 1);
    CHECK_FALSE (heard.empty());
    CHECK (heard != "Clean 808");
    s.pane().sound().stepPreset (-1);
    CHECK (heard == "Clean 808");
}

TEST_CASE ("a recorded instrument says how to get sounds when there are no packs", "[ui][sampled]")
{
    const auto before = sampled::packFolder();
    const juce::TemporaryFile empty ("packs");
    sampled::setPackFolder (empty.getFile().getFullPathName().toStdString());

    {
        Sound s ("a = track.add('A')\nd = device.add(a, 'instrument')");
        auto* picker = Sound::find<SoundPicker> (*s.devices().panel (1));
        REQUIRE (picker != nullptr);
        CHECK (picker->title() == "Get sounds");
        CHECK (picker->text().contains ("sound pack"));
        CHECK (picker->text().contains ("SoundFont"));
    }

    sampled::setPackFolder (before);
}
