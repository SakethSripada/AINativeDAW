#include "UiFixture.h"
#include "commands/CompareCommand.h"
#include "commands/PresetCommands.h"
#include "commands/TrackSound.h"
#include "devices/Catalog.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/CompressorHistory.h"
#include "ui/devices/frame/DeviceWindow.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
struct Bench : UiFixture
{
    explicit Bench (const std::string& type) : UiFixture ("t = track.add('One')\ndevice.add(t, '" + type + "')")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        frame = std::make_unique<DeviceFrame> (view->state(), *view->state().scene.device (1));
        frame->setSize (frame->idealSize().x, frame->idealSize().y);
        frame->refresh();
    }

    ~Bench()                                { frame.reset(); }

    float value (std::string_view id)       { ShownDevice d (view->state(), 1); return d.value (id); }
    te::Plugin& plugin()                    { return *session.project().device (1); }
    void run (const std::string& script)    { const auto done = session.run (script, {}); INFO ((done ? std::string() : done.error().message)); REQUIRE (done); frame->refresh(); }

    std::unique_ptr<DeviceFrame> frame;
};

struct Placed { std::string id; juce::Rectangle<int> area; };

/** The controls that can be seen, in the coordinates of `root`. */
void collect (juce::Component& root, juce::Component& parent, std::vector<Placed>& placed)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        const auto area = root.getLocalArea (child, child->getLocalBounds());
        if (auto* control = dynamic_cast<ParameterControl*> (child)) placed.push_back ({ control->id, area });
        else if (dynamic_cast<DeviceDisplay*> (child) != nullptr)    placed.push_back ({ "a display", area });
        else if (dynamic_cast<SidechainChoice*> (child) != nullptr)  placed.push_back ({ "sidechain", area });
        else collect (root, *child, placed);
    }
}

void checkPlaces (juce::Component& root)
{
    std::vector<Placed> placed;
    collect (root, root, placed);
    REQUIRE_FALSE (placed.empty());
    for (std::size_t i = 0; i < placed.size(); ++i)
    {
        INFO (placed[i].id << " at " << placed[i].area.toString());
        CHECK_FALSE (placed[i].area.isEmpty());
        CHECK (root.getLocalBounds().contains (placed[i].area));
        for (std::size_t k = i + 1; k < placed.size(); ++k)
        {
            INFO ("and " << placed[k].id << " at " << placed[k].area.toString());
            CHECK_FALSE (placed[i].area.intersects (placed[k].area));
        }
    }
}
}

//==============================================================================
TEST_CASE ("a device is switched between two states in one undo step", "[ui][devices][faces]")
{
    Bench b ("compressor");
    b.run ("device.set(1, ratio='8', attack='30 ms')");
    b.run ("device.compare(1, 'B')");
    CHECK (commands::comparedState (b.plugin()) == 'B');
    CHECK (b.value ("ratio") == Approx (8));                        // B begins as A was

    b.run ("device.set(1, ratio='2')");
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
    b.run ("device.compare(1, 'B')");
    b.run ("device.set(1, ratio='12')");
    const auto revision = b.session.revision();
    UiFixture::click (*b.frame->top().compare(), { 5, 10 }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    CHECK (b.session.revision() == revision + 1);
    CHECK (commands::comparedState (b.plugin()) == 'B');

    b.run ("device.compare(1, 'A')");
    CHECK (b.value ("ratio") == Approx (12));
}

TEST_CASE ("both states keep the name of their preset", "[ui][devices][faces]")
{
    Bench b ("compressor");
    const auto all = presets::all();
    const auto preset = std::ranges::find (all, std::string ("compressor"), &presets::Preset::device);
    REQUIRE (preset != all.end());
    b.run ("device.compare(1, 'B')");
    b.run ("preset.load(1, '" + preset->name + "')");
    CHECK (b.frame->top().presets()->name() == juce::String (preset->name));
    CHECK_FALSE (b.frame->top().presets()->isChanged());

    b.run ("device.compare(1, 'A')");
    CHECK (b.frame->top().presets()->name().isEmpty());
    b.run ("device.compare(1, 'B')");
    CHECK (b.frame->top().presets()->name() == juce::String (preset->name));
    CHECK_FALSE (b.frame->top().presets()->isChanged());

    b.run ("device.set(1, hold='90 ms')");
    CHECK (b.frame->top().presets()->isChanged());
}

TEST_CASE ("the two states of an instrument are two sounds", "[ui][devices][faces]")
{
    const auto all = presets::all();
    const auto second = std::ranges::find_if (all, [] (auto& p) { return p.device == "wavetable" && p.name != "Glass Bell"; });
    REQUIRE (second != all.end());

    UiFixture ui ("sound.add('Glass Bell')");
    const auto sound = [&] { return commands::soundOf (ui.session.project(), *ui.session.project().device (1)).name; };
    REQUIRE (ui.session.run ("device.compare(1, 'B')", {}));
    REQUIRE (ui.session.run ("preset.load(1, '" + second->name + "')", {}));
    CHECK (sound() == second->name);
    REQUIRE (ui.session.run ("device.compare(1, 'A')", {}));
    CHECK (sound() == "Glass Bell");
    REQUIRE (ui.session.run ("device.compare(1, 'B')", {}));
    CHECK (sound() == second->name);
}

//==============================================================================
TEST_CASE ("the full page of every device has each setting exactly once", "[ui][devices][faces]")
{
    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        Bench b { std::string (type.id) };
        b.frame->setPage (Page::full);
        auto shown = b.frame->settingsShown();
        std::ranges::sort (shown);

        ShownDevice device (b.view->state(), 1);
        std::vector<std::string> all;
        for (int i = 0; i < device.numParameters(); ++i) if (device.info (i).id != devices::bypassId) all.emplace_back (device.info (i).id);
        std::ranges::sort (all);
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
            std::vector<Placed> placed;
            collect (*b.frame, b.frame->bottom(), placed);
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
    b.run ("device.set(1, ratio='8')");                             // which the simple page shows
    CHECK_FALSE (b.frame->bottom().hasMore());
    b.run ("device.set(1, hold='90 ms')");
    CHECK (b.frame->bottom().hasMore());
}

TEST_CASE ("the controls of the compressor keep inside its pages and apart from each other", "[ui][devices][faces]")
{
    Bench b ("compressor");
    for (auto page : { Page::simple, Page::full })
    {
        INFO ((page == Page::simple ? "simple" : "full"));
        b.frame->setPage (page);
        checkPlaces (*b.frame);
    }

    DevicePanel docked (b.view->state(), *b.view->state().scene.device (1));
    docked.setSize (docked.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
    INFO ("docked");
    checkPlaces (docked);
}

TEST_CASE ("the line in the compressor's history is its threshold", "[ui][devices][faces]")
{
    Bench b ("compressor");
    b.run ("device.set(1, threshold='-20 dB')");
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

    REQUIRE (ui.session.run ("device.delete(1)", {}));
    CHECK (ui.session.project().device (1) == nullptr);
    WindowMemory::get().fromText ({});
}
