#include "PendingMessages.h"
#include "UiFixture.h"
#include "commands/AutomationCommands.h"
#include "commands/PluginCommands.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginParameters.h"
#include "ui/devices/plugins/PluginEdits.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
/** What the plugin's side does when somebody uses its window. */
struct Hosted : test::UiFixture
{
    Hosted()
    {
        auto& library = plugins::PluginLibrary::of (*engine);
        library.forgetAll();
        REQUIRE (library.scanNow ({ juce::FileSearchPath (DAW_TEST_PLUGIN_FOLDER), false }).blocked.isEmpty());
        REQUIRE (session.run ("k = track.add('Keys')\ndevice.add(k, 'test plug')", {}));
    }

    te::ExternalPlugin& plugin()            { return dynamic_cast<te::ExternalPlugin&> (*session.project().device (1)); }
    juce::AudioPluginInstance& instance()   { return *plugin().getAudioPluginInstance(); }

    juce::AudioProcessorParameter& knob (const char* name)
    {
        for (auto* p : instance().getParameters()) if (p->getName (50) == name) return *p;
        FAIL ("no such knob");
        return *instance().getParameters()[0];
    }

    float valueOf (const char* name)        { return plugins::findParameter (plugin(), name)->getCurrentExplicitValue(); }
    static void wait (int milliseconds)     { test::handleMessagesFor (milliseconds); }

    void turn (const char* name, std::initializer_list<float> way)
    {
        auto& k = knob (name);
        k.beginChangeGesture();
        for (float v : way) { k.setValueNotifyingHost (v); wait (30); }
        k.endChangeGesture();
    }
};
}

TEST_CASE_METHOD (Hosted, "a knob that is turned in a plugin's window is one step of the history", "[ui][plugins]")
{
    PluginEdits edits (view->state(), plugin());
    const auto revision = session.revision();
    const float before = valueOf ("Gain");

    turn ("Gain", { 0.5f, 0.4f, 0.3f });
    CHECK (session.revision() == revision);
    wait (700);
    REQUIRE (session.revision() == revision + 1);
    CHECK (session.undoableSteps().back().label == "Test Plugin: Gain");
    CHECK (session.undoableSteps().back().changes.front().toString() == "d1.Gain \"0 dB\" > \"-38.4 dB\"");
    CHECK (valueOf ("Gain") == Approx (0.3f));

    REQUIRE (session.undo());
    CHECK (valueOf ("Gain") == Approx (before));
    CHECK (knob ("Gain").getValue() == Approx (before));
    wait (700);
    CHECK (session.canRedo());                  // what the plugin says about it is no new step
    REQUIRE (session.redo());
    CHECK (knob ("Gain").getValue() == Approx (0.3f));
}

TEST_CASE_METHOD (Hosted, "another sound chosen in a plugin's window is one step, whatever it changes", "[ui][plugins]")
{
    PluginEdits edits (view->state(), plugin());
    wait (1300);                                // plugins settle after their window has opened
    const auto revision = session.revision();

    // More than knobs changed, so everything the plugin saves is what undo goes back to.
    for (auto* p : instance().getParameters()) p->setValueNotifyingHost (0.9f);
    instance().updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
    wait (700);
    REQUIRE (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (knob ("Gain").getValue() == Approx (60.0f / 72.0f).margin (0.001));
    CHECK (knob ("Level").getValue() == Approx (0.5f).margin (0.001));
}

TEST_CASE_METHOD (Hosted, "what a plugin does by itself when its window opens is no step", "[ui][plugins]")
{
    PluginEdits edits (view->state(), plugin());
    const auto revision = session.revision();
    knob ("Gain").setValueNotifyingHost (0.7f);
    wait (700);
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (Hosted, "a knob that a modulator moves can still be turned in the plugin's window", "[ui][plugins]")
{
    REQUIRE (session.run ("m = mod.add(t1, macro); m.value = 0; mod.route(m, d1.Gain, 20%)", {}));
    PluginEdits edits (view->state(), plugin());
    turn ("Gain", { 0.5f, 0.4f });
    wait (700);
    CHECK (valueOf ("Gain") == Approx (0.4f));
    CHECK (session.undoableSteps().back().label == "Test Plugin: Gain");
}

TEST_CASE_METHOD (Hosted, "undo right after a knob was turned undoes just that", "[ui][plugins]")
{
    REQUIRE (session.run ("d1.Level = '@0.2'", {}));
    PluginEdits edits (view->state(), plugin());
    turn ("Gain", { 0.4f, 0.3f });
    REQUIRE (session.undo());
    CHECK (valueOf ("Gain") == Approx (60.0f / 72.0f).margin (0.001));
    CHECK (valueOf ("Level") == Approx (0.2f));
    REQUIRE (session.redo());
    CHECK (valueOf ("Gain") == Approx (0.3f));
}

TEST_CASE_METHOD (Hosted, "a change by somebody else while a knob is turned leaves the knob's way whole", "[ui][plugins]")
{
    PluginEdits edits (view->state(), plugin());
    auto& gain = knob ("Gain");
    const float before = valueOf ("Gain");
    gain.beginChangeGesture();
    gain.setValueNotifyingHost (0.5f);
    wait (30);
    REQUIRE (session.run ("d1.Level = '@0.2'", {}));
    gain.setValueNotifyingHost (0.3f);
    gain.endChangeGesture();
    wait (700);

    REQUIRE (session.undoableSteps().back().label == "Test Plugin: Gain");
    REQUIRE (session.undo());
    CHECK (valueOf ("Gain") == Approx (before));
    CHECK (valueOf ("Level") == Approx (0.2f));
}

TEST_CASE_METHOD (Hosted, "a knob turned in a plugin's window while the song plays is automated when that is asked for", "[ui][plugins][automation]")
{
    auto& w = view->state();
    const AutomationKey gain { deviceRef (1), "Gain" };
    PluginEdits edits (w, plugin());
    const float before = valueOf ("Gain");
    const auto points = [&] { return commands::automationPoints (session.project(), *plugins::findParameter (plugin(), "Gain")); };

    const auto reaches = [&] (float level) { const auto all = points(); return std::any_of (all.begin(), all.end(), [=] (auto& p) { return std::abs (p.level - level) < 0.01f; }); };

    wait (300);                                 // a sound card that is still being set up stops the song
    transport.play();
    wait (100);
    REQUIRE (transport.isPlaying());
    turn ("Gain", { 0.5f, 0.4f });
    wait (700);
    CHECK (points().empty());
    REQUIRE (w.lastTouched() != nullptr);
    CHECK (*w.lastTouched() == gain);
    REQUIRE (session.undo());

    w.setWritesAutomation (true);
    const auto steps = session.undoableSteps().size();

    SECTION ("where there was no curve")
    {
        turn ("Gain", { 0.5f, 0.4f, 0.3f });
        wait (100);
        REQUIRE (points().size() >= 2);
        CHECK (points().front().at == 0);
        CHECK (reaches (0.3f));
        CHECK (points().back().level == Approx (before).margin (0.01));          // it goes on where it was
        CHECK (session.undoableSteps().size() == steps + 1);
        CHECK (session.undoableSteps().back().label == "Test Plugin: Gain automation");
        CHECK_FALSE (plugins::findParameter (plugin(), "Gain")->isCurrentlyRecording());

        REQUIRE (session.undo());
        CHECK (points().empty());
        CHECK (valueOf ("Gain") == Approx (before));
    }

    SECTION ("over a curve, which the knob doesn't follow while a hand has it")
    {
        REQUIRE (session.run ("automation.set(d1.Gain, '1=@0.9 9=@0.9')", {}));
        const auto drawn = points();
        auto& k = knob ("Gain");
        k.beginChangeGesture();
        k.setValueNotifyingHost (0.2f);
        wait (200);
        CHECK (plugins::findParameter (plugin(), "Gain")->isCurrentlyRecording());
        CHECK (k.getValue() == Approx (0.2f));
        k.endChangeGesture();
        wait (100);
        CHECK (reaches (0.2f));
        CHECK (points().back().at == drawn.back().at);
        REQUIRE (session.undo());
        REQUIRE (points().size() == drawn.size());
        for (std::size_t i = 0; i < drawn.size(); ++i) CHECK (points()[i].level == Approx (drawn[i].level));
    }

    SECTION ("over a single point")
    {
        REQUIRE (session.run ("automation.set(d1.Gain, '1=@0.9')", {}));
        turn ("Gain", { 0.5f, 0.2f });
        wait (100);
        REQUIRE (session.undo());
        REQUIRE (points().size() == 1);
        CHECK (points().front().level == Approx (0.9f));
    }

    SECTION ("until the song stops")
    {
        auto& k = knob ("Gain");
        k.beginChangeGesture();
        k.setValueNotifyingHost (0.4f);
        wait (60);
        transport.stop();
        for (int i = 0; i < 100 && points().empty(); ++i) wait (50);           // a busy computer takes its time
        CHECK (points().size() >= 2);
        CHECK_FALSE (plugins::findParameter (plugin(), "Gain")->isCurrentlyRecording());
        k.endChangeGesture();
    }
}
