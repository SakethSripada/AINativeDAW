#include "LibraryFixture.h"
#include "PendingMessages.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginParameters.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/plugins/PluginView.h"
#include "ui/devices/plugins/PluginWindow.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
struct Hosted : UiFixture
{
    Hosted()
    {
        auto& library = plugins::PluginLibrary::of (*engine);
        library.forgetAll();
        REQUIRE (library.scanNow ({ juce::FileSearchPath (DAW_TEST_PLUGIN_FOLDER), false }).blocked.isEmpty());
        REQUIRE (session.run ("k = track.add('Keys')\ndevice.add(k, 'test plug')", {}));
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (View::sound);
    }

    te::Plugin* plugin()                    { return session.project().device (1); }
    PluginView& panel()                     { return dynamic_cast<PluginView&> (*dynamic_cast<DevicesView&> (*view->views().pane (View::sound)).panel (1)->body()); }
};

/** Notes whether the plugin was still loaded when its window went away. */
struct Witness final : juce::ComponentListener
{
    explicit Witness (te::Plugin& p) : plugin (dynamic_cast<te::ExternalPlugin&> (p)), window (p.windowState->pluginWindow.get())
    {
        if (window != nullptr) window->addComponentListener (this);
    }

    void componentBeingDeleted (juce::Component&) override
    {
        hasClosed = true;
        wasLoaded = plugin.getAudioPluginInstance() != nullptr;
    }

    te::ExternalPlugin& plugin;
    juce::Component* window;
    bool hasClosed = false, wasLoaded = false;
};

bool hasScreen()                            { return ! juce::Desktop::getInstance().getDisplays().displays.isEmpty(); }
}

TEST_CASE_METHOD (Hosted, "a plugin shows its parameters as bars, and those that were moved last", "[ui][plugins]")
{
    CHECK (panel().shownParameters() == juce::StringArray { "Gain", "Cutoff", "Mode", "Level", "Level (2)", "Bypass" });

    const auto children = panel().getChildren();
    const auto presets = std::find_if (children.begin(), children.end(), [] (auto* c) { return c->getName() == "Presets"; });
    REQUIRE (presets != children.end());
    CHECK ((*presets)->isEnabled());
    CHECK (panel().getLocalBounds().contains ((*presets)->getBounds()));

    auto& gain = *panel().bar (0);
    const auto revision = session.revision();
    drag (gain, { 100, 10 }, { 40, 10 });
    CHECK (session.revision() == revision + 1);
    const auto* parameter = plugins::findParameter (dynamic_cast<te::ExternalPlugin&> (*plugin()), "gain");
    REQUIRE (parameter != nullptr);
    const float moved = parameter->getCurrentValue();
    CHECK (moved < 0.7f);
    panel().refresh();
    CHECK (gain.getValue() == Approx (moved));

    REQUIRE (session.undo());
    CHECK (plugins::findParameter (dynamic_cast<te::ExternalPlugin&> (*plugin()), "gain")->getCurrentValue() == Approx (60.0f / 72.0f).margin (0.001));
}

TEST_CASE_METHOD (Hosted, "a plugin's window closes before the plugin goes", "[ui][plugins]")
{
    if (! hasScreen()) SKIP ("needs a screen");

    openDevice (view->state(), 1);
    auto* state = plugin()->windowState.get();
    REQUIRE (state->isWindowShowing());
    CHECK (state->pluginWindow->getHeight() == PluginWindow::headerHeight + 160);
    Witness witness (*plugin());

    SECTION ("when it is deleted")
    {
        deleteDevice (view->state(), 1);
        CHECK (plugin() == nullptr);
    }

    SECTION ("when undo takes it away")
    {
        REQUIRE (session.undo());
        CHECK (plugin() == nullptr);
    }

    SECTION ("when its track is deleted")
    {
        REQUIRE (session.run ("track.delete(t1)", {}));
    }

    SECTION ("when the project closes")
    {
        view.reset();
    }

    CHECK (witness.hasClosed);
    CHECK (witness.wasLoaded);
}

TEST_CASE_METHOD (Hosted, "a plugin's window opens again where it was", "[ui][plugins]")
{
    if (! hasScreen()) SKIP ("needs a screen");

    openDevice (view->state(), 1);
    auto* state = plugin()->windowState.get();
    REQUIRE (state->isWindowShowing());
    state->pluginWindow->setTopLeftPosition (140, 90);
    state->closeWindowExplicitly();
    CHECK_FALSE (state->isWindowShowing());

    openDevice (view->state(), 1);
    REQUIRE (state->isWindowShowing());
    CHECK (state->pluginWindow->getPosition() == juce::Point<int> (140, 90));
}

TEST_CASE_METHOD (Hosted, "several plugins' windows don't hide each other, and say whose they are", "[ui][plugins]")
{
    if (! hasScreen()) SKIP ("needs a screen");
    REQUIRE (session.run ("b = track.add('Bass')\ndevice.add(b, 'test plug')", {}));
    openDevice (view->state(), 1);
    openDevice (view->state(), 2);
    auto* first = session.project().device (1)->windowState->pluginWindow.get();
    auto* second = session.project().device (2)->windowState->pluginWindow.get();
    REQUIRE (first != nullptr);
    REQUIRE (second != nullptr);
    CHECK (first->getPosition().getDistanceFrom (second->getPosition()) >= PluginWindow::headerHeight);
    CHECK (first->getName() == "Test Plugin - Keys");
    CHECK (second->getName() == "Test Plugin - Bass");

    REQUIRE (session.run ("t2.name = 'Sub'", {}));
    test::handleMessagesUntil ([&] { return second->getName() == "Test Plugin - Sub"; });
    CHECK (second->getName() == "Test Plugin - Sub");

    {
        const FloatingWindow::Aside aside;
        CHECK_FALSE (first->isVisible());
        CHECK_FALSE (second->isVisible());
    }

    CHECK (first->isVisible());
    CHECK (second->isVisible());
}

TEST_CASE ("the picker isn't covered by a plugin's window, and the window of what it adds covers no other", "[ui][plugins][picker]")
{
    if (! hasScreen()) SKIP ("needs a screen");
    test::LibraryFixture f;
    auto& library = plugins::PluginLibrary::of (*f.engine);
    library.forgetAll();
    REQUIRE (library.scanNow ({ juce::FileSearchPath (DAW_TEST_PLUGIN_FOLDER), false }).blocked.isEmpty());
    test::handlePendingMessages();              // the catalog hears of it
    REQUIRE (f.session.run ("device.add(t1, 'test plug')", {}));
    openDevice (f.w(), 1);
    auto* window = f.session.project().device (1)->windowState->pluginWindow.get();
    REQUIRE (window != nullptr);

    auto& picker = f.pick ({ .what = PickerRequest::What::effect, .track = 1 });
    CHECK_FALSE (window->isVisible());
    picker.searchFor ("test plug");
    REQUIRE (picker.sounds().chosen() != nullptr);
    REQUIRE_FALSE (picker.sounds().canHear());
    CHECK (picker.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK (f.view->picker() == nullptr);
    CHECK (f.session.project().device (2) != nullptr);
    CHECK (window->isVisible());

    // It was open all the time, so the new one's window leaves its header free.
    auto* added = f.session.project().device (2)->windowState->pluginWindow.get();
    REQUIRE (added != nullptr);
    CHECK (added->getPosition().getDistanceFrom (window->getPosition()) >= PluginWindow::headerHeight);
}

TEST_CASE_METHOD (Hosted, "the bar says how far a search for plugins is, beside messages, and stops when it is over", "[ui][plugins]")
{
    auto* bar = find<HintBar> (*view);
    REQUIRE (bar != nullptr);
    auto& library = plugins::PluginLibrary::of (*engine);
    bar->say ("Something to read");
    library.forgetAll();
    library.startScan ({ juce::FileSearchPath (DAW_TEST_PLUGIN_FOLDER), false });
    CHECK (test::handleMessagesUntil ([&] { return bar->shownProgress().startsWith ("Looking for plugins"); }));
    CHECK (bar->said() == "Something to read");
    CHECK (test::handleMessagesUntil ([&] { return ! library.isScanning() && bar->shownProgress().isEmpty(); }));
    CHECK (bar->said() == "Found the plugin Test Plugin");
}

TEST_CASE ("a new window opens in the middle, and leaves what was clicked in sight", "[ui][windows]")
{
    const juce::Rectangle<int> screen (0, 25, 1600, 975), main (0, 25, 1600, 975);
    const juce::Point<int> size (700, 400);
    const auto placed = [&] (juce::Point<int> clicked) { const auto at = FloatingWindow::placeFor (size, main, screen, clicked); return juce::Rectangle<int> (at.x, at.y, size.x, size.y); };

    CHECK (placed ({ 60, 700 }).getCentre().getDistanceFrom (main.getCentre()) <= 1);
    for (juce::Point<int> clicked : { juce::Point<int> (800, 650), { 800, 330 }, { 500, 600 }, { 1100, 500 }, { 800, 512 } })
    {
        INFO (clicked.toString());
        const auto window = placed (clicked);
        CHECK (screen.contains (window));
        CHECK_FALSE (window.expanded (20).contains (clicked));
    }

    // Too large to go anywhere else, it stays in the middle.
    CHECK (FloatingWindow::placeFor ({ 1500, 900 }, main, screen, { 800, 500 }) == juce::Point<int> (50, 62));
}
