#include "FaceBench.h"
#include "InstrumentShots.h"
#include "commands/Properties.h"
#include "devices/TableFile.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "ui/devices/faces/WavetableFace.h"
#include <catch2/catch_approx.hpp>
#include <map>
#include <set>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using daw::test::UiFixture;

namespace
{
/** The window of a synth. Scripts call it d1. */
struct SynthBench : test::FaceBench
{
    enum Part { oscillators, sounds, filters, envelopes, lfos, connections };

    explicit SynthBench (const std::string& script = {}) : FaceBench ("wavetable") { if (! script.empty()) run (script); }

    WavetableFace& face()                   { return dynamic_cast<WavetableFace&> (FaceBench::face()); }
    void refresh()                          { frame->refresh(); }
    void showPart (Part part)               { frame->setPage (Page::full); face().showPart (part); refresh(); }
    std::string text (const std::string& id) { return commands::findProperty (session.project(), deviceRef (1), id)->get (session.project(), deviceRef (1)); }

    template <class C>
    void eachShown (const std::function<void (C&)>& call, juce::Component* parent = nullptr)
    {
        for (auto* child : (parent != nullptr ? *parent : *frame).getChildren())
        {
            if (! child->isVisible()) continue;
            if (auto* c = dynamic_cast<C*> (child)) call (*c);
            eachShown<C> (call, child);
        }
    }

    template <class C>
    C& shown()                              { C* found = nullptr; eachShown<C> ([&] (C& c) { if (found == nullptr) found = &c; }); REQUIRE (found != nullptr); return *found; }

    ParameterKnob* showingKnob (std::string_view id)
    {
        ParameterKnob* found = nullptr;
        eachShown<ParameterKnob> ([&] (auto& k) { if (k.id == id) found = &k; });
        return found;
    }
};
}

TEST_CASE ("dropping a source of modulation on a knob connects it once", "[ui][devices][wavetable]")
{
    SynthBench rack;
    rack.showPart (SynthBench::filters);
    auto& chip = rack.face().strip().chip (dsp::wavetable::source::lfo);
    auto* cutoff = rack.showingKnob ("filter1.cutoff");
    REQUIRE (cutoff != nullptr);

    const auto revision = rack.session.revision();
    for (int times : { 1, 2 })
    {
        INFO (times);
        UiFixture::drag (chip, { 5, 5 }, chip.getLocalPoint (cutoff, juce::Point<int> (20, 15)));
        CHECK (rack.session.revision() == revision + 1);
        CHECK (rack.text ("connections") == "LFO 1 > filter1.cutoff 2oct");
    }

    // Dropped beside every knob, nothing happens.
    UiFixture::drag (chip, { 5, 5 }, { 5, 100 });
    CHECK (rack.session.revision() == revision + 1);
}

TEST_CASE ("a connection is changed in its row, in the unit of what it moves", "[ui][devices][wavetable]")
{
    SynthBench rack ("device.connect(d1, 'LFO 1', 'pitch', 1st)\ndevice.connect(d1, 'Envelope 2', 'filter1.cutoff', 2oct)");
    rack.face().strip().chip (dsp::wavetable::source::velocity).onChoose();     // has nothing to set, so the list shows
    rack.refresh();

    auto& list = *UiFixture::find<ModulationList> (rack.face());
    std::vector<SliderBar*> bars;
    const std::function<void (juce::Component&)> search = [&] (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* bar = dynamic_cast<SliderBar*> (child)) bars.push_back (bar);
            search (*child);
        }
    };
    search (list);
    REQUIRE (bars.size() == 4);             // amount and curve of each
    CHECK (bars[0]->text() == "+1.0 st");
    CHECK (bars[2]->text() == "+2.0 oct");
    CHECK (*bars[2]->spec().read ("-3") == Approx (-3 / std::log2 (2200.0)));
    CHECK (*bars[0]->spec().read ("12 st") == Approx (0.25));

    const auto revision = rack.session.revision();
    UiFixture::drag (*bars[0], { 40, 8 }, { 40 + bars[0]->getWidth() / 8, 8 });
    CHECK (rack.session.revision() == revision + 1);
    const auto after = rack.text ("connections");
    CHECK (after.starts_with ("LFO 1 > pitch 12."));                // an eighth of the bar is a quarter of 48 semitones
    CHECK (after.ends_with (", Envelope 2 > filter1.cutoff 2oct"));
}

TEST_CASE ("connections can be told apart in the list", "[ui][devices][wavetable]")
{
    std::string script = "d1.osc1.modMode = 'Phase'";
    const std::string targets[] { "env2.attack", "env2.decay", "env2.sustain", "env2.release", "filter1.resonance", "osc1.modAmount", "osc2.warp", "lfo1.rate", "osc1.position" };
    for (auto& target : targets) script += "\ndevice.connect(d1, 'Alternate', '" + target + "', " + (target.ends_with ("sustain") ? "6dB" : target.starts_with ("env") ? "x2" : target.ends_with ("rate") ? "1oct" : "10%") + ", via='Envelope 2')";
    SynthBench rack (script);
    rack.face().strip().chip (dsp::wavetable::source::velocity).onChoose();
    rack.refresh();

    std::set<juce::String> shown;
    int numChoices = 0;
    const std::function<void (juce::Component&)> search = [&] (juce::Component& c)
    {
        if (auto* choice = dynamic_cast<Dropdown*> (&c); choice != nullptr)
        {
            INFO (choice->shownText());
            CHECK (choice->showsAll());
            shown.insert (choice->shownText());
            ++numChoices;
        }
        for (auto* child : c.getChildren()) search (*child);
    };
    search (*UiFixture::find<ModulationList> (rack.face()));
    CHECK (numChoices == 27);
    CHECK (shown.contains ("Envelope 2 sustain"));
    CHECK (shown.contains ("Envelope 2 decay"));
}

TEST_CASE ("the shape Curve of an LFO is drawn with points", "[ui][devices][wavetable]")
{
    SynthBench rack ("d1.lfo1.shape = 'Curve'\nd1.lfo1.curve = '0=1 1=-1'");
    rack.face().strip().chip (dsp::wavetable::source::lfo).onChoose();
    rack.refresh();

    CurveEditor* editor = nullptr;
    const std::function<void (juce::Component&)> search = [&] (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* e = dynamic_cast<CurveEditor*> (child); e != nullptr && e->isShowing()) editor = e;
            if (auto* e = dynamic_cast<CurveEditor*> (child); e != nullptr && editor == nullptr && e->isVisible() && e->getParentComponent()->isVisible()) editor = e;
            search (*child);
        }
    };
    search (rack.face());
    REQUIRE (editor != nullptr);

    const auto end = editor->positionOf (1, -1).toInt();
    const auto revision = rack.session.revision();
    UiFixture::drag (*editor, end, editor->positionOf (1, 0).toInt());
    CHECK (rack.text ("lfo1.curve") == "0=1 1=0");
    CHECK (rack.session.revision() == revision + 1);
    REQUIRE (rack.session.undo());
    rack.refresh();
    CHECK (editor->curve().toString() == "0=1 1=-1");

    // Escape takes the drag back, and moving on without letting go changes nothing.
    UiFixture::drag (*editor, end, editor->positionOf (1, 0).toInt(), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (rack.frame->cancelDrag());
    rack.refresh();
    editor->mouseDrag (UiFixture::event (*editor, end.translated (0, -30), end));
    editor->mouseUp (UiFixture::event (*editor, end.translated (0, -30), end));
    CHECK (rack.text ("lfo1.curve") == "0=1 1=-1");
}

TEST_CASE ("audio dropped on an oscillator becomes its table", "[ui][devices][wavetable]")
{
    const juce::TemporaryFile file (".wav");
    REQUIRE (devices::writeTableFile (*dsp::tableFromFormula ("partials 7: 1/h^(1+x)").table, file.getFile()));
    SynthBench rack ("d1.osc1.formula = 'wave: sine(p)'");
    auto& display = rack.shown<TableDisplay>();
    const auto arrive = [&] { devices::waitForSamples (rack.session.project().edit()); rack.refresh(); };
    arrive();
    CHECK (display.isOwn());

    const auto revision = rack.session.revision();
    const auto path = file.getFile().getFullPathName();
    REQUIRE (display.isInterestedInFileDrag ({ path }));
    CHECK (! display.isInterestedInFileDrag ({ "/notes.txt" }));
    display.filesDropped ({ path }, 10, 10);
    arrive();
    CHECK (rack.text ("osc1.file") == path.toStdString());
    CHECK (rack.text ("osc1.formula").empty());
    CHECK (rack.session.revision() == revision + 1);

    ShownDevice shown (rack.view->state(), 1);
    const auto& synth = *shown.processor<dsp::WavetableDevice>();
    REQUIRE (synth.userTable (0) != nullptr);
    CHECK (synth.userTable (0)->numFrames() == 7);
    CHECK (synth.userTable (1) == nullptr);

    REQUIRE (rack.session.undo());
    arrive();
    CHECK (synth.userTable (0)->numFrames() == 32);
}

TEST_CASE ("audio dropped on the synth's sample or grains is what they play", "[ui][devices][wavetable]")
{
    const juce::TemporaryFile file (".wav");
    REQUIRE (devices::writeTableFile (*dsp::tableFromFormula ("partials 7: 1/h^(1+x)").table, file.getFile()));
    const auto path = file.getFile().getFullPathName();
    SynthBench rack ("d1.sample.on = on\nd1.grain.on = on");
    rack.showPart (SynthBench::sounds);
    ShownDevice shown (rack.view->state(), 1);
    const auto& synth = *shown.processor<dsp::WavetableDevice>();

    for (auto [source, id] : { std::pair (0, "sample.file"), std::pair (1, "grain.file") })
    {
        INFO (id);
        rack.refresh();
        std::vector<SoundDisplay*> displays;
        rack.eachShown<SoundDisplay> ([&] (auto& d) { displays.push_back (&d); });
        REQUIRE (displays.size() == 2);
        auto* display = displays[(std::size_t) source];
        CHECK_FALSE (display->isOwn());
        REQUIRE (display->isInterestedInFileDrag ({ path }));
        CHECK_FALSE (display->isInterestedInFileDrag ({ "/notes.txt" }));

        const auto revision = rack.session.revision();
        display->filesDropped ({ path }, 10, 10);
        devices::waitForSamples (rack.session.project().edit());
        rack.refresh();
        CHECK (rack.text (id) == path.toStdString());
        CHECK (rack.session.revision() == revision + 1);
        CHECK (display->isOwn());
        REQUIRE (synth.userSound (source) != nullptr);
        CHECK (synth.userSound (source)->numFrames() == 7 * dsp::exportedCycle);

        REQUIRE (rack.session.undo());
        devices::waitForSamples (rack.session.project().edit());
        rack.refresh();
        CHECK_FALSE (display->isOwn());
    }
}

TEST_CASE ("every source of modulation can be dragged from the full page", "[ui][devices][wavetable]")
{
    SynthBench b;
    b.showPart (SynthBench::filters);
    auto* cutoff = b.showingKnob ("filter1.cutoff");
    REQUIRE (cutoff != nullptr);

    int expected = 0;
    for (int source = dsp::wavetable::source::envelope; source < dsp::wavetable::source::count; ++source)
    {
        INFO (source);
        b.face().strip().showBankOf (source);
        auto& chip = b.face().strip().chip (source);
        REQUIRE (chip.isVisible());
        UiFixture::drag (chip, { 4, 4 }, chip.getLocalPoint (cutoff, juce::Point<int> (20, 15)));
        const auto text = b.text ("connections");
        CHECK ((int) std::ranges::count (text, '>') == ++expected);
    }
}

TEST_CASE ("the picture of the synth is of the first sound source that is on", "[ui][devices][wavetable]")
{
    SynthBench b;
    CHECK (b.face().shownSource() == 0);
    b.run ("d1.osc1.on = off\nd1.osc3.on = on");
    CHECK (b.face().shownSource() == 2);
    b.run ("d1.osc3.on = off\nd1.grain.on = on");
    CHECK (b.face().shownSource() == 4);
    b.shown<SoundDisplay>();
}

TEST_CASE ("a sound without macros shows the knobs that matter in every sound", "[ui][devices][wavetable]")
{
    SynthBench b;
    CHECK (b.showingKnob ("macro1") == nullptr);
    CHECK (b.showingKnob ("filter1.cutoff") != nullptr);

    b.run ("d1.macroNames = 'Shine'\ndevice.connect(d1, 'Macro 1', 'filter1.cutoff', 2oct)");
    CHECK (b.showingKnob ("filter1.cutoff") == nullptr);
    REQUIRE (b.showingKnob ("macro1") != nullptr);
    CHECK (b.showingKnob ("macro1")->name() == "Shine");
    CHECK (b.showingKnob ("macro2")->name() == "Macro 2");
}

TEST_CASE ("the bright wave of the synth is where modulation takes it", "[ui][devices][wavetable]")
{
    SynthBench b ("d1.osc1.position = 20\nd1.macro1 = 50\ndevice.connect(d1, 'Macro 1', 'osc1.position', 40%)");
    auto& wave = b.shown<TableDisplay>();
    CHECK (wave.position() == Approx (0.4f).margin (0.01));

    b.run ("d1.env2.attack = 0.001\nd1.env2.sustain = 0\ndevice.connect(d1, 'Envelope 2', 'osc1.position', 40%)");
    ShownDevice device (b.view->state(), 1);
    b.refresh();
    CHECK (wave.position() == Approx (0.4f).margin (0.01));
    test::playNotes (device, { 60 });
    b.refresh();
    juce::Thread::sleep (20);
    b.refresh();
    CHECK (wave.position() > 0.6f);
}

TEST_CASE ("the wave of the synth is dragged to its position", "[ui][devices][wavetable]")
{
    SynthBench b ("d1.osc1.position = 0");
    auto& wave = b.shown<TableDisplay>();
    const auto revision = b.session.revision();
    b.dragHandle (wave, "Position", { 0, -juce::roundToInt ((float) wave.getHeight() * 0.3f) });
    CHECK (b.value ("osc1.position") == Approx (50).margin (2));
    CHECK (b.session.revision() == revision + 1);
}

TEST_CASE ("a note runs along the envelope that shapes it", "[ui][devices][wavetable]")
{
    SynthBench b ("d1.env1.attack = 0.05\nd1.env1.decay = 1\nd1.env1.sustain = -6\nd1.env1.release = 0.05");
    ShownDevice device (b.view->state(), 1);
    auto& shape = b.shown<EnvelopeEditor>();
    CHECK (shape.marks().empty());
    test::playNotes (device, { 60 });
    b.refresh();
    REQUIRE (shape.marks().size() == 1);
    const float before = shape.marks().front().x;
    juce::Thread::sleep (120);
    b.refresh();
    REQUIRE (shape.marks().size() == 1);
    CHECK (shape.marks().front().x > before);
    test::endNotes (device);
    b.refresh();
    juce::Thread::sleep (80);
    b.refresh();
    CHECK (shape.marks().empty());
}

TEST_CASE ("keys under an instrument have names and light up with its notes", "[ui][devices][wavetable]")
{
    SynthBench b;
    auto& keys = b.shown<KeysDisplay>();
    CHECK (keys.hintAt (keys.areaOf (60).getCentre().toInt(), {}).subject == "C4");
    CHECK (keys.hintAt (keys.areaOf (61).getCentre().toInt(), {}).subject.startsWith ("C"));

    ShownDevice device (b.view->state(), 1);
    test::PaintMarks marks (*b.frame);
    test::playNotes (device, { 60 });
    b.refresh();
    CHECK (marks.take().containsPoint (b.frame->getLocalPoint (&keys, keys.areaOf (60).getCentre().toInt())));
}

TEST_CASE ("controls of an oscillator that share a row end where the row does", "[ui][devices][wavetable]")
{
    SynthBench b;
    b.showPart (SynthBench::oscillators);
    std::map<std::string, int> ends;
    b.eachShown<ParameterControl> ([&] (auto& c) { ends[c.id] = c.getRight(); });
    for (auto* id : { "osc1.route", "osc1.phase", "osc1.detuneCurve", "osc1.warpSpread" }) CHECK (ends.at (id) == ends.at ("osc1.modSource"));
}
