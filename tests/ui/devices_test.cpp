#include "devices/Catalog.h"
#include "EngineFixture.h"
#include "Rack.h"
#include "commands/PresetCommands.h"
#include "commands/Properties.h"
#include "commands/Query.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/GenericView.h"
#include "ui/devices/ParameterText.h"
#include "ui/devices/displays/LevelHistory.h"
#include "ui/devices/displays/ReductionDial.h"
#include "ui/devices/displays/WaveHistory.h"
#include "ui/devices/eq/EqGraph.h"
#include "ui/devices/views/LevelViews.h"
#include "ui/devices/views/MultibandView.h"
#include "ui/devices/views/SlicerView.h"
#include "ui/devices/views/HarmonyView.h"
#include "ui/devices/views/TimeGateView.h"
#include "ui/devices/views/TuneView.h"
#include "ui/devices/displays/StepRows.h"
#include "ui/devices/wavetable/WavetablePages.h"
#include "ui/theme/FocusShape.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::Rack;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
struct Equalizer : Rack
{
    Equalizer() : Rack ("device.add(a, 'eq')") {}

    EqGraph& graph()                        { return *find<EqGraph> (body (1)); }
    juce::Point<int> at (double hz, double db)
    {
        const FrequencyAxis axis { (float) graph().getWidth() };
        return { juce::roundToInt (axis.xOf ((float) hz)), juce::roundToInt ((float) graph().getHeight() * (0.5 - 0.5 * db / graph().decibelRange())) };
    }

    void doubleClick (juce::Point<int> p)
    {
        click (graph(), p);
        graph().mouseDoubleClick (event (graph(), p, p, left, 2));
        frame();
    }
};
}

TEST_CASE_METHOD (Equalizer, "a double click adds a band where the pointer is", "[ui][devices][eq]")
{
    REQUIRE (graph().getWidth() >= 480);
    REQUIRE (graph().getHeight() >= 200);
    doubleClick (at (1000, 9));
    CHECK (value (1, "b1.on") > 0.5f);
    CHECK (value (1, "b1.freq") == Approx (1000).epsilon (0.02));
    CHECK (value (1, "b1.gain") == Approx (9).margin (0.3));

    REQUIRE (session.undo());
    CHECK (value (1, "b1.on") < 0.5f);
}

TEST_CASE_METHOD (Equalizer, "dragging a band moves frequency and gain in one undo step", "[ui][devices][eq]")
{
    doubleClick (at (1000, 6));
    const auto revision = session.revision();
    drag (graph(), at (1000, 6), at (4000, -6));
    CHECK (value (1, "b1.freq") == Approx (4000).epsilon (0.05));
    CHECK (value (1, "b1.gain") == Approx (-6).margin (0.5));
    CHECK (session.revision() == revision + 1);

    REQUIRE (session.undo());
    CHECK (value (1, "b1.freq") == Approx (1000).epsilon (0.02));
}

TEST_CASE_METHOD (Equalizer, "the wheel over a band changes its Q", "[ui][devices][eq]")
{
    doubleClick (at (1000, 6));
    const float before = value (1, "b1.q");
    const auto p = at (1000, 6);
    graph().mouseMove (event (graph(), p, p, 0));
    graph().mouseWheelMove (event (graph(), p, p, 0), { 0.0f, 0.25f, false, false, false });
    ValueControl::finishWheelEdit();
    CHECK (value (1, "b1.q") != before);
}

//==============================================================================
TEST_CASE ("every built-in device has a view whose controls keep inside it", "[ui][devices]")
{
    for (const char* type : { "eq", "sampler", "instrument", "bass808", "compressor", "multiband", "gate", "transient", "deesser", "clipper", "drum", "wavetable", "steps", "reverb", "delay", "graindelay",
                              "filter", "timegate", "slicer", "limiter", "saturator", "crush", "utility", "modulation", "shifter", "arp", "chord", "scale", "humanize", "noteecho",
                              "tune", "harmony", "vocoder", "convolution", "tape", "character", "resonance", "amp",
                              "fm", "epiano", "organ", "mallet", "rotary", "kit" })
    {
        INFO (type);
        Rack rack ("device.add(a, '" + std::string (type) + "')");
        auto& body = rack.body (1);
        CHECK (dynamic_cast<GenericView*> (&body) == nullptr);
        CHECK (body.getHeight() >= DeviceView::height);

        const std::function<void (juce::Component&)> check = [&] (juce::Component& parent)
        {
            std::vector<juce::Component*> controls;
            for (auto* child : parent.getChildren()) if (child->isVisible() && dynamic_cast<ParameterControl*> (child) != nullptr) controls.push_back (child);

            for (auto* c : controls)
            {
                INFO (dynamic_cast<ParameterControl*> (c)->id << " " << c->getBounds().toString());
                CHECK (parent.getLocalBounds().contains (c->getBounds()));
                CHECK (c->getHeight() >= 16);           // a column that is too long squeezes the last ones
                for (auto* face : c->getChildren()) CHECK (c->getLocalBounds().contains (focusRingAround (*face).area));
                for (auto* other : controls)
                    if (other != c)
                    {
                        INFO ("over " << dynamic_cast<ParameterControl*> (other)->id << " " << other->getBounds().toString());
                        CHECK_FALSE (c->getBounds().intersects (other->getBounds()));
                    }
            }

            for (auto* child : parent.getChildren()) if (child->isVisible()) check (*child);
        };
        check (body);
    }
}

TEST_CASE ("controls that share a row end where the row does", "[ui][devices]")
{
    const auto control = [] (juce::Component& body, const std::string& id)
    {
        ParameterControl* found = nullptr;
        const std::function<void (juce::Component&)> look = [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (! child->isVisible()) continue;
                if (auto* c = dynamic_cast<ParameterControl*> (child); c != nullptr && c->id == id) found = c;
                look (*child);
            }
        };
        look (body);
        INFO (id);
        REQUIRE (found != nullptr);
        return body.getLocalArea (found->getParentComponent(), found->getBounds());
    };

    Equalizer eq;
    eq.doubleClick (eq.at (1000, 9));       // the controls of a band show once there is one
    CHECK (control (eq.body (1), "mix").getRight() == eq.body (1).getLocalArea (eq.graph().getParentComponent(), eq.graph().getBounds()).getRight());
    CHECK (control (eq.body (1), "b1.release").getRight() == control (eq.body (1), "b1.channel").getRight());
    CHECK (control (eq.body (1), "b1.attack").getWidth() == control (eq.body (1), "b1.release").getWidth());
}

TEST_CASE ("devices are added, reordered, copied, deleted and switched from the chain", "[ui][devices]")
{
    Rack rack ("device.add(a, 'eq')\ndevice.add(a, 'delay')\ndevice.add(a, 'utility')");
    auto& w = rack.view->state();
    using Types = std::vector<std::string>;

    placeDevice (w, 3, 1, 0, false);
    CHECK (rack.chain (1) == Types { "utility", "eq", "delay" });
    CHECK (rack.panel (3).getX() < rack.panel (1).getX());

    // One step each, also where the copy is made and then moved.
    const auto revision = rack.session.revision();
    placeDevice (w, 3, 1, 3, true);
    CHECK (rack.chain (1) == Types { "utility", "eq", "delay", "utility" });
    CHECK (rack.session.revision() == revision + 1);

    w.selection.setDevice (1);
    rack.devices().performAction (Action::remove);
    CHECK (rack.chain (1) == Types { "utility", "delay", "utility" });
    REQUIRE (rack.session.undo());
    CHECK (rack.chain (1) == Types { "utility", "eq", "delay", "utility" });

    toggleDevice (w, 1);
    CHECK_FALSE (w.scene.device (1)->isActive);
}

TEST_CASE ("the knobs of a device have its own color, whatever the track has", "[ui][devices]")
{
    Rack rack ("d = device.add(a, 'saturator')\nd.drive = 20\na.color = '#62b0c4'");
    const auto pixelsOf = [&] (juce::Colour c)
    {
        auto* knob = UiFixture::find<ParameterKnob> (rack.body (1));
        juce::Image image (juce::Image::ARGB, knob->getWidth(), knob->getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (image);
        knob->paintEntireComponent (g, true);

        int found = 0;
        for (int y = 0; y < image.getHeight(); ++y) for (int x = 0; x < image.getWidth(); ++x) found += image.getPixelAt (x, y) == c;
        return found;
    };

    const auto own = DeviceLook::of ("saturator").accent;
    CHECK (pixelsOf (own) > 10);

    REQUIRE (rack.session.run ("t1.color = '#9294dc'", {}));
    rack.frame();
    CHECK (pixelsOf (own) > 10);
    CHECK (pixelsOf (rack.view->state().scene.track (1)->color) == 0);
}

TEST_CASE ("a drag in a drawing changes the parameters under it", "[ui][devices]")
{
    Rack rack ("device.add(a, 'utility')");
    auto& field = *UiFixture::find<StereoField> (rack.body (1));
    const int middle = field.getWidth() / 2, y = field.getHeight() / 2;
    const int reach = middle - 10;

    UiFixture::drag (field, { middle + reach / 2, y }, { middle + reach, y });
    CHECK (rack.value (1, "width") == Approx (200).margin (3));
    REQUIRE (rack.session.undo());
    CHECK (rack.value (1, "width") == Approx (100));
}

TEST_CASE ("notes of the key are left out and used again with a click", "[ui][devices]")
{
    Rack rack ("d = device.add(a, 'tune')\nd.follow = off\nd.root = 'C'\nd.scale = 'Major'");
    auto& keys = *UiFixture::find<NoteKeys> (rack.body (1));
    const auto at = [&] (int note) { return juce::Point<int> (keys.getWidth() * (2 * note + 1) / 24, keys.getHeight() / 2); };
    UiFixture::click (keys, at (4));
    CHECK (rack.value (1, "noteE") == 0.0f);
    rack.frame();
    UiFixture::click (keys, at (4));
    CHECK (rack.value (1, "noteE") == 1.0f);

    // C sharp isn't in the key, so there is nothing to switch.
    const auto revision = rack.session.revision();
    UiFixture::click (keys, at (1));
    CHECK (rack.session.revision() == revision);
}

TEST_CASE ("a harmony voice is dragged to its place on the stage", "[ui][devices]")
{
    Rack rack ("device.add(a, 'harmony')");
    auto& stage = *UiFixture::find<HarmonyStage> (rack.body (1));
    const float width = (float) stage.getWidth() - 28.0f, height = (float) stage.getHeight() - 28.0f;
    const auto at = [&] (float pan, float level) { return juce::Point<float> (14.0f + (pan * 0.005f + 0.5f) * width, 14.0f + (6.0f - level) / 36.0f * height).roundToInt(); };
    const auto revision = rack.session.revision();
    UiFixture::drag (stage, at (-45, -7), at (-90, -20));
    CHECK (rack.value (1, "voice1.pan") == Approx (-90).margin (2));
    CHECK (rack.value (1, "voice1.level") == Approx (-20).margin (0.5));
    CHECK (rack.session.revision() == revision + 1);
}

TEST_CASE ("a click on a pattern plays it", "[ui][devices]")
{
    Rack rack ("device.add(a, 'timegate')");
    auto& list = *UiFixture::find<GatePatternList> (rack.body (1));
    UiFixture::click (list, { list.getWidth() * 3 / 16, list.getHeight() * 3 / 8 });         // second column, second row
    CHECK (rack.value (1, "pattern") == Approx (10));
}

TEST_CASE ("steps are drawn with a drag as one change, and rows keep their own length", "[ui][devices][steps]")
{
    Rack rack ("d = device.add(a, 'steps')\nd.pan = '-50 50 0'");
    auto& rows = *UiFixture::find<StepRows> (rack.body (1));
    rows.refresh();
    const auto revision = rack.session.revision();
    const auto at = [&] (int row, int step, float height) { const auto c = rows.cell (row, step); return juce::Point<int> (c.getCentreX(), c.getY() + juce::roundToInt (height * (float) c.getHeight())); };

    UiFixture::drag (rows, at (0, 0, 0.9f), at (0, 3, 1.5f));
    rack.frame();
    CHECK (rack.text (1, "volume").ends_with (" 0 . . . . . . . . . . . ."));
    CHECK_FALSE (rack.text (1, "volume").starts_with ("."));
    CHECK (rack.session.revision() == revision + 1);

    // The third row goes round after three steps, so the fifth cell is its second step.
    UiFixture::drag (rows, at (2, 4, 0.01f), at (2, 4, 0.01f));
    rack.frame();
    CHECK (rack.text (1, "pan") == "-50 100 .");

    REQUIRE (rack.session.undo());
    rack.frame();
    CHECK (rack.text (1, "pan") == "-50 50 0");
}

TEST_CASE ("macros carry the names that the sound gives them", "[ui][devices][wavetable]")
{
    Rack rack ("d = device.add(a, 'wavetable')\nd.macroNames = 'Tone, Movement'");
    ShownDevice shown (rack.view->state(), 1);
    MacroPage page (shown);
    page.refresh();
    std::vector<juce::String> names;
    for (auto* c : page.getChildren()) names.push_back (dynamic_cast<ParameterKnob&> (*c).name());
    REQUIRE (names.size() == 8);
    CHECK (names[1] == "Movement");
    CHECK (names[2] == "Macro 3");
}

TEST_CASE ("the compressor and limiter show how much they take away", "[ui][devices]")
{
    for (const char* type : { "compressor", "limiter" })
    {
        INFO (type);
        Rack rack ("d = device.add(a, '" + std::string (type) + "')\n" + (type == std::string_view ("limiter") ? "d.gain = 24" : "d.threshold = -40"));
        ShownDevice shown (rack.view->state(), 1);
        auto& processor = *shown.processor<dsp::Processor>();
        processor.prepare ({ 48000.0, 512 });
        for (int i = 0; i < shown.numParameters(); ++i) processor.setParameter ((std::size_t) i, shown.value (i));
        processor.reset();

        std::vector<float> left (512), right (512);
        for (int i = 0; i < 100; ++i)
        {
            for (std::size_t n = 0; n < left.size(); ++n) left[n] = right[n] = 0.5f * std::sin (0.05f * (float) (n + (std::size_t) i * 512));
            dsp::Block block { .left = left.data(), .right = right.data(), .numSamples = 512 };
            processor.process (block);
        }

        const auto reduction = [&]
        {
            if (auto* history = UiFixture::find<LevelHistory> (rack.body (1))) { history->refresh(); return (double) history->reduction(); }
            auto& dial = *UiFixture::find<ReductionDial> (rack.body (1));
            dial.refresh();
            return dial.shown();
        };
        CHECK (reduction() == 0.0);
        rack.transport.play();
        CHECK (reduction() > 3.0);
    }
}

/** Plays a steady tone through a device, which nothing has prepared without a sound card. */
static void playTone (ShownDevice& shown, float amplitude, const std::function<void()>& afterEachBlock)
{
    auto& processor = *shown.processor<dsp::Processor>();
    for (int i = 0; i < shown.numParameters(); ++i) processor.setParameter ((std::size_t) i, shown.value (i));
    processor.prepare ({ 48000.0, 512 });
    processor.reset();
    std::vector<float> left (512), right (512);
    for (int i = 0; i < 100; ++i)
    {
        for (std::size_t n = 0; n < left.size(); ++n) left[n] = right[n] = amplitude * std::sin (0.05f * (float) (n + (std::size_t) i * 512));
        dsp::Block block { .left = left.data(), .right = right.data(), .numSamples = 512 };
        processor.process (block);
        afterEachBlock();
    }
}

TEST_CASE ("the waves of a device show how it changed them", "[ui][devices]")
{
    for (const auto& [settings, expected] : { std::pair { "d = device.add(a, 'gate')\nd.threshold = -10\nd.range = 20", -20.0f },
                                              std::pair { "d = device.add(a, 'clipper')\nd.input = 12\nd.ceiling = -6\nd.knee = 0", -6.0f } })
    {
        INFO (settings);
        Rack rack (settings);
        ShownDevice shown (rack.view->state(), 1);
        auto& waves = *UiFixture::find<WaveHistory> (rack.body (1));
        waves.refresh();
        playTone (shown, 0.25f, [&] { waves.refresh(); });
        CHECK (waves.change() == Approx (expected).margin (0.3));

        // The device stops sending when nobody looks.
        auto& tap = shown.processor<dsp::HasWaves>()->waveTap();
        CHECK (tap.isActive());
        rack.view->views().open (View::mixer);
        rack.view->state().selectTrack (2);
        rack.view->views().open (View::sound);
        rack.frame();
        CHECK_FALSE (tap.isActive());
    }
}

TEST_CASE ("a press on a band shows its settings, and drags move thresholds and splits", "[ui][devices]")
{
    Rack rack ("device.add(a, 'multiband')");
    auto& graph = *UiFixture::find<MultibandGraph> (rack.body (1));
    graph.refresh();
    const auto width = (float) graph.getWidth(), height = (float) graph.getHeight();
    const FrequencyAxis axis { width };
    CHECK (graph.currentBand() == 1);

    const auto at = [] (float x, float y) { return juce::Point<float> (x, y).roundToInt(); };

    UiFixture::click (graph, at (axis.xOf (8000), height * 0.8f));
    CHECK (graph.currentBand() == 2);
    rack.frame();

    const float middle = 0.5f * (axis.xOf (2500) + width);
    UiFixture::drag (graph, at (middle, 24.0f / 80.0f * height), at (middle, 40.0f / 80.0f * height));
    CHECK (rack.value (1, "b3.threshold") == Approx (-40).margin (0.6));

    UiFixture::drag (graph, at (axis.xOf (2500), height * 0.9f), at (axis.xOf (5000), height * 0.9f));
    CHECK (rack.value (1, "split2") == Approx (5000).epsilon (0.03));
}

TEST_CASE ("a preset is loaded as one undo step", "[ui][devices]")
{
    Rack rack ("device.add(a, 'drum')");
    const auto before = rack.value (1, "model");
    REQUIRE (rack.view->state().perform<commands::PresetLoad> ({ DeviceRef { 1 }, "Tight Snare" }));
    CHECK (rack.value (1, "model") == 1.0f);
    REQUIRE (rack.session.undo());
    CHECK (rack.value (1, "model") == before);
}

TEST_CASE ("values show no more digits than matter", "[ui][devices]")
{
    CHECK (frequencyText (192.591) == "193 Hz");
    CHECK (frequencyText (1234.5) == "1.23 kHz");
    CHECK (timeText (12.345) == "12.3 ms");

    dsp::ParameterInfo mix { "mix", "Mix", 0, 100, 100, dsp::Unit::percent };
    CHECK (parameterText (mix, 45.2931) == "45 %");
    dsp::ParameterInfo tune { "tune", "Tune", -100, 100, 0, dsp::Unit::cents };
    CHECK (parameterText (tune, 12.71) == "+13 ct");
    CHECK (parameterText (tune, -0.2) == "0 ct");

    // Notes are shown with real signs, and what is shown can be read again.
    const dsp::ParameterInfo root { "root", "Root", 0, 127, 60, dsp::Unit::semitones };
    // The same word can be a count in one device and a width or a pitch in another.
    const auto textOf = [] (const char* type, std::string_view id, double v)
    {
        const auto device = devices::findType (type)->create();
        return parameterText (*std::ranges::find (device->parameters(), id, &dsp::ParameterInfo::id), v);
    };
    CHECK (textOf ("wavetable", "osc1.spread", 80) == "80 %");
    CHECK (textOf ("chord", "spread", 2) == "2");
    CHECK (textOf ("tune", "transpose", 3.5) == "+3.50 st");
    CHECK (textOf ("scale", "transpose", 2) == "+2");
    CHECK (parameterText (root, 61) == juce::String (juce::CharPointer_UTF8 ("C\xe2\x99\xaf" "4")));
    CHECK (parameterSpec (root, "Root").read (parameterText (root, 61)) == 61.0);
}

TEST_CASE ("things from the library go to the place in the chain where they are dropped", "[ui][devices][library]")
{
    Rack rack ("device.add(a, 'drum')\ndevice.add(a, 'eq')\ndevice.add(a, 'slicer')\ndevice.add(b, 'sampler')");
    auto& view = rack.devices();
    const auto leftEdgeOf = [&] (int device) { return view.getLocalPoint (&rack.panel (device), juce::Point<int> (4, 100)); };
    const auto drop = [&] (juce::Point<int> at, const LibraryItem& item)
    {
        const auto found = view.dropAt (at, { item });
        REQUIRE (found);
        INFO (found->script);
        REQUIRE (rack.session.run (found->script.toStdString(), {}));
        return found->hint;
    };

    const auto reverb = LibraryItem::of (*library::Catalog::get().find ("reverb"));
    CHECK (drop (leftEdgeOf (2), reverb) == "Adds Reverb to Lead");
    CHECK (rack.chain (1)[2] == "reverb");          // behind both instruments
    CHECK (rack.chain (1)[3] == "eq");
    REQUIRE (rack.session.undo());

    const auto snare = LibraryItem::of (*library::Catalog::get().find ("drum/Tight Snare"));
    CHECK (drop (leftEdgeOf (1), snare) == "Tight Snare in Drum Synth");
    CHECK (rack.value (1, "model") == 1.0f);

    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 4800);
    const auto sound = LibraryItem::of (file.getFile());
    const auto before = rack.chain (1);
    drop (leftEdgeOf (3), sound);
    CHECK (rack.chain (1) == before);
    CHECK (commands::read (rack.session, "d3.sample", {})->find (file.getFile().getFileName().toStdString()) != std::string::npos);

    rack.view->state().selectTrack (masterChannel);
    const auto refused = view.dropAt ({ 40, 40 }, { sound });
    REQUIRE (refused);
    CHECK (refused->script.isEmpty());
    CHECK (refused->hint.startsWith ("Not here: "));
    drop ({ 40, 40 }, reverb);
    CHECK (rack.chain (masterChannel) == std::vector<std::string> { "reverb" });
}

TEST_CASE ("cuts of a slicer are added, moved, removed and undone on the waveform", "[ui][devices]")
{
    juce::TemporaryFile file (".wav");
    std::vector<float> tone (88200);
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.4f * std::sin ((float) i * 0.05f);
    test::writeAudio (file.getFile(), tone);

    Rack rack ("d = device.add(a, 'slicer')\nd.sample = '" + file.getFile().getFullPathName().toStdString() + "'\nd.sliceMode = 'Manual'");
    devices::waitForSamples (rack.session.project().edit());
    auto& wave = *rack.find<SlicerWave> (rack.body (1));
    int frames = 0;
    juce::TimedCallback untilReady ([&] { rack.frame(); if (wave.isReady() || ++frames > 200) juce::MessageManager::getInstance()->stopDispatchLoop(); });
    untilReady.startTimer (20);
    juce::MessageManager::getInstance()->runDispatchLoop();
    untilReady.stopTimer();
    REQUIRE (wave.isReady());
    REQUIRE (wave.numSlices() == 1);

    const auto at = [&] (double seconds) { return juce::Point<int> (juce::roundToInt (seconds / 2.0 * wave.getWidth()), 60); };
    const auto text = [&] { const auto t = *commands::read (rack.session, "d1.slices"); return juce::String (t.substr (t.find ('=') + 1)).unquoted(); };

    wave.mouseDoubleClick (UiFixture::event (wave, at (1.0), at (1.0), Rack::left, 2));
    rack.frame();
    CHECK (wave.numSlices() == 2);
    CHECK (text().getDoubleValue() == Approx (1.0).margin (0.01));

    rack.drag (wave, at (1.0), at (1.5));
    rack.frame();
    CHECK (wave.numSlices() == 2);
    CHECK (text().fromLastOccurrenceOf ("+", false, false).getDoubleValue() == Approx (1.5).margin (0.01));

    wave.mouseDoubleClick (UiFixture::event (wave, at (1.5), at (1.5), Rack::left, 2));
    rack.frame();
    CHECK (wave.numSlices() == 1);
    for (int i = 0; i < 3; ++i) REQUIRE (rack.session.undo());
    rack.frame();
    CHECK (text().isEmpty());
}
