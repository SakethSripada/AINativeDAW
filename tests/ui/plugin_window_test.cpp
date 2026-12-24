#include "UiFixture.h"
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
        view->editors().show (Editor::devices);
    }

    te::Plugin* plugin()                    { return session.project().device (1); }
    PluginView& panel()                     { return dynamic_cast<PluginView&> (*dynamic_cast<DevicesView&> (*view->editors().currentPane()).panel (1)->body()); }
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
