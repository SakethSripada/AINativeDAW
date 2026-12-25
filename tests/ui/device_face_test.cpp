#include "FaceBench.h"
#include "commands/CompareCommand.h"
#include "commands/PresetCommands.h"
#include "commands/TrackSound.h"
#include "devices/Catalog.h"
#include "library/Presets.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/displays/CompressorHistory.h"
#include "ui/devices/eq/EqGraph.h"
#include "ui/devices/faces/DeviceFace.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Bench = daw::test::FaceBench;
using daw::test::UiFixture;
using daw::test::checkPlaces;
using Catch::Approx;

//==============================================================================
TEST_CASE ("a device is switched between two states in one undo step", "[ui][devices][faces]")
{
    Bench b ("compressor");
    b.run ("d1.ratio = 8\nd1.attack = 30ms");
    b.run ("device.compare(d1, 'B')");
    CHECK (commands::comparedState (b.plugin()) == 'B');
    CHECK (b.value ("ratio") == Approx (8));                        // B begins as A was

    b.run ("d1.ratio = 2");
    const auto revision = b.session.revision();
    auto& compare = *b.frame->top().compare();
    UiFixture::click (compare, { 5, 10 });
    CHECK (b.session.revision() == revision + 1);
    CHECK (compare.state() == 'A');
    CHECK (b.value ("ratio") == Approx (8));
    CHECK (b.value ("attack") == Approx (30));

    UiFixture::click (compare, { 5, 10 });                          // it is there already
    CHECK (b.session.revision() == revision + 1);

    REQUIRE (b.session.undo());
    CHECK (commands::comparedState (b.plugin()) == 'B');
    CHECK (b.value ("ratio") == Approx (2));
}

TEST_CASE ("copying to the other state leaves this one alone", "[ui][devices][faces]")
{
    Bench b ("compressor");
    b.run ("device.compare(d1, 'B')");
    b.run ("d1.ratio = 12");
    const auto revision = b.session.revision();
    UiFixture::click (*b.frame->top().compare(), { 5, 10 }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    CHECK (b.session.revision() == revision + 1);
    CHECK (commands::comparedState (b.plugin()) == 'B');

    b.run ("device.compare(d1, 'A')");
    CHECK (b.value ("ratio") == Approx (12));
}

TEST_CASE ("both states keep the name of their preset", "[ui][devices][faces]")
{
    Bench b ("compressor");
    const auto all = presets::all();
    const auto preset = std::ranges::find (all, std::string ("compressor"), &presets::Preset::device);
    REQUIRE (preset != all.end());
    b.run ("device.compare(d1, 'B')");
    b.run ("preset.load(d1, '" + preset->name + "')");
    CHECK (b.frame->top().presets()->name() == juce::String (preset->name));
    CHECK_FALSE (b.frame->top().presets()->isChanged());

    b.run ("device.compare(d1, 'A')");
    CHECK (b.frame->top().presets()->name().isEmpty());
    b.run ("device.compare(d1, 'B')");
    CHECK (b.frame->top().presets()->name() == juce::String (preset->name));
    CHECK_FALSE (b.frame->top().presets()->isChanged());

    b.run ("d1.hold = 40ms");
    CHECK (b.frame->top().presets()->isChanged());
}

TEST_CASE ("the two states of an instrument are two sounds", "[ui][devices][faces]")
{
    const auto all = presets::all();
    const auto second = std::ranges::find_if (all, [] (auto& p) { return p.device == "wavetable" && p.name != "Glass Bell"; });
    REQUIRE (second != all.end());

    UiFixture ui ("sound.add('Glass Bell')");
    const auto sound = [&] { return commands::soundOf (ui.session.project(), *ui.session.project().device (1)).name; };
    REQUIRE (ui.session.run ("device.compare(d1, 'B')", {}));
    REQUIRE (ui.session.run ("preset.load(d1, '" + second->name + "')", {}));
    CHECK (sound() == second->name);
    REQUIRE (ui.session.run ("device.compare(d1, 'A')", {}));
    CHECK (sound() == "Glass Bell");
    REQUIRE (ui.session.run ("device.compare(d1, 'B')", {}));
    CHECK (sound() == second->name);
}

//==============================================================================
/** What the page has, sorted. One with bands shows the settings of the chosen one, so each is chosen in turn. */
static std::vector<std::string> settingsOnPage (Bench& b)
{
    auto shown = b.frame->settingsShown();
    if (auto* graph = daw::test::UiFixture::find<EqGraph> (*b.frame))
    {
        for (int band = 0; band < dsp::eq::numBands; ++band) graph->addBand();
        for (int band = 0; band < dsp::eq::numBands; ++band)
        {
            graph->setCurrentBand (band);
            b.frame->refresh();
            for (auto& id : b.frame->settingsShown()) if (id.starts_with (EqGraph::idOf (band, ""))) shown.push_back (id);
        }
    }

    std::ranges::sort (shown);
    return shown;
}

TEST_CASE ("the full page of every device has each setting exactly once", "[ui][devices][faces]")
{
    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        Bench b { std::string (type.id) };
        b.frame->setPage (Page::full);

        ShownDevice device (b.view->state(), 1);
        std::vector<std::string> all;
        for (int i = 0; i < device.numParameters(); ++i) if (device.info (i).id != devices::bypassId) all.emplace_back (device.info (i).id);
        std::ranges::sort (all);

        // Parts of a page take turns, and only what is in the frame is on each of them.
        auto* face = dynamic_cast<DeviceFace*> (b.frame->simplePage());
        const auto inFrame = DeviceFooter::settingsOf (device);
        std::vector<std::string> shown;
        for (int part = 0; part < (face != nullptr ? face->numParts() : 1); ++part)
        {
            if (face != nullptr) face->showPart (part);
            for (auto& id : settingsOnPage (b)) if (part == 0 || std::ranges::count (inFrame, std::string_view (id)) == 0) shown.push_back (id);
        }
        std::ranges::sort (shown);

        // Its sounds are too many for a grid, which has the families. The list below it has them all.
        if (type.id == "drum") if (const auto model = std::ranges::find (shown, "model"); model != shown.end()) shown.erase (model);
        CHECK (shown == all);
    }
}

TEST_CASE ("the mix is in the same place in every device", "[ui][devices][faces]")
{
    std::optional<int> fromRight;
    int seen = 0;
    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        Bench b { std::string (type.id) };
        for (auto page : { Page::simple, Page::full })
        {
            b.frame->setPage (page);
            std::vector<daw::test::PlacedControl> placed;
            daw::test::collectControls (*b.frame, b.frame->bottom(), placed);
            for (auto& p : placed)
            {
                if (p.id != "mix") continue;
                const int distance = b.frame->getWidth() - p.area.getX();
                CHECK (distance == fromRight.value_or (distance));
                fromRight = distance;
                ++seen;
            }
        }
    }
    CHECK (seen > 10);
}

TEST_CASE ("a dot on Full says that something there was changed", "[ui][devices][faces]")
{
    Bench b ("compressor");
    CHECK_FALSE (b.frame->bottom().hasMore());
    b.run ("d1.ratio = 8");                             // which the simple page shows
    CHECK_FALSE (b.frame->bottom().hasMore());
    b.run ("d1.hold = 40ms");
    CHECK (b.frame->bottom().hasMore());
}

TEST_CASE ("the dot on Full follows a simple page that changes with its settings", "[ui][devices][faces]")
{
    Bench delay ("delay");
    delay.run ("device.set(d1, 'sync=Off; leftTime=200 ms')");
    CHECK_FALSE (delay.frame->bottom().hasMore());
    delay.run ("d1.drive = 20");
    CHECK (delay.frame->bottom().hasMore());

    Bench multiband ("multiband");
    multiband.run ("d1.b3.threshold = -30");                // as near as that of the band shown
    CHECK_FALSE (multiband.frame->bottom().hasMore());
}

TEST_CASE ("the controls of every face keep inside its pages and apart from each other", "[ui][devices][faces]")
{
    int numFaces = 0;
    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        Bench b { std::string (type.id) };
        auto* face = dynamic_cast<DeviceFace*> (b.frame->simplePage());
        if (face == nullptr) continue;
        ++numFaces;

        for (auto page : { Page::simple, Page::full })
        {
            b.frame->setPage (page);
            for (int part = 0; part < (page == Page::full ? face->numParts() : 1); ++part)
            {
                INFO ((page == Page::simple ? "simple" : "full") << " " << part);
                if (page == Page::full) face->showPart (part);
                checkPlaces (*b.frame);
            }
        }

        // As low as it gets, and higher, where only the drawings grow.
        DevicePanel docked (b.view->state(), *b.view->state().scene.device (1));
        for (int height : { DeviceView::height, DeviceView::height + 140 })
        {
            docked.setSize (docked.idealWidth(), DevicePanel::headerHeight + height);
            INFO ("docked, " << height);
            checkPlaces (docked);
        }
    }
    CHECK (numFaces >= 7);
}

TEST_CASE ("a wide device can be dragged by its header beside the preset", "[ui][devices][faces]")
{
    Bench b ("wavetable");
    DevicePanel docked (b.view->state(), *b.view->state().scene.device (1));
    docked.setSize (docked.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
    docked.setVisible (true);
    CHECK (docked.getComponentAt (docked.getWidth() - 100, DevicePanel::headerHeight / 2) == &docked);
}

TEST_CASE ("the line in the compressor's history is its threshold", "[ui][devices][faces]")
{
    Bench b ("compressor");
    b.run ("d1.threshold = -20dB");
    auto& history = *UiFixture::find<CompressorHistory> (*b.frame);
    CHECK (history.isExample());
    const auto yOf = [&] (float db) { return juce::roundToInt ((3.0f - db) / 63.0f * (float) (history.getHeight() - 18)); };
    const auto revision = b.session.revision();
    UiFixture::drag (history, { 100, yOf (-20.0f) }, { 160, yOf (-40.0f) });
    CHECK (b.value ("threshold") == Approx (-40.0f).margin (0.6));
    CHECK (b.session.revision() == revision + 1);
}

//==============================================================================
TEST_CASE ("the page and size of a window are remembered for each kind of device", "[ui][devices][faces]")
{
    WindowMemory memory;
    juce::String kept;
    memory.onChanged = [&] (const juce::String& text) { kept = text; };
    memory.set ("compressor", { Page::full, 1.25 });
    memory.set ("eq", { Page::simple, 0.75 });

    WindowMemory next;
    next.fromText (kept);
    CHECK (next.of ("compressor").page == Page::full);
    CHECK (next.of ("compressor").zoom == Approx (1.25));
    CHECK (next.of ("eq").page == Page::simple);
    CHECK (next.of ("eq").zoom == Approx (0.75));
    CHECK (next.of ("reverb").zoom == Approx (1.0));
}

TEST_CASE ("the window of a device opens again where it was, on the same page", "[ui][devices][faces]")
{
    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty()) SKIP ("needs a screen");
    UiFixture ui ("t = track.add('One')\ndevice.add(t, 'compressor')");
    WindowMemory::get().fromText ({});

    openDevice (ui.view->state(), 1);
    auto* state = ui.session.project().device (1)->windowState.get();
    auto* window = dynamic_cast<DeviceWindow*> (state->pluginWindow.get());
    REQUIRE (window != nullptr);
    window->setTopLeftPosition (70, 50);
    window->setZoom (0.75);
    CHECK (window->getWidth() == 570);
    window->content().bottom().onPage (Page::full);
    state->closeWindowExplicitly();

    openDevice (ui.view->state(), 1);
    window = dynamic_cast<DeviceWindow*> (state->pluginWindow.get());
    REQUIRE (window != nullptr);
    CHECK (window->getPosition() == juce::Point<int> (70, 50));
    CHECK (window->content().page() == Page::full);
    CHECK (window->zoom() == Approx (0.75));

    if (const auto removed = ui.session.run ("device.delete(d1)", {}); ! removed) FAIL (removed.error().message);
    CHECK (ui.session.project().device (1) == nullptr);
    WindowMemory::get().fromText ({});
}
