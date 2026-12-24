#include "FaceBench.h"
#include "InstrumentShots.h"
#include "dsp/devices/mallet/MalletModels.h"
#include "ui/devices/displays/DrawbarDisplay.h"
#include "ui/devices/displays/OrganKeys.h"
#include "ui/devices/displays/StrikeDisplay.h"
#include "ui/devices/displays/TineDisplay.h"
#include "ui/devices/faces/ChoiceGrid.h"
#include "ui/devices/faces/KitFace.h"
#include "ui/devices/faces/RotaryFace.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::test;
using namespace daw::ui;
using Catch::Approx;

namespace
{
/** The middle of where one can take hold of a point in a drawing. */
juce::Point<int> placeOf (DeviceDisplay& display, const juce::String& name)
{
    juce::Rectangle<int> area;
    for (int y = 0; y < display.getHeight(); ++y)
        for (int x = 0; x < display.getWidth(); ++x)
            if (display.hintAt ({ x, y }, {}).subject == name) area = area.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : area.getUnion ({ x, y, 1, 1 });
    INFO (name);
    REQUIRE_FALSE (area.isEmpty());
    return area.getCentre();
}

juce::Point<int> middleOf (juce::Rectangle<int> r)      { return r.getCentre(); }

/** What frames mark for painting, one after the other, until nothing moves any more or it takes too long. */
bool comesToRest (DeviceFrame& frame, PaintMarks& marks, int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (juce::Time::getMillisecondCounter() < end)
    {
        frame.refresh();
        marks.take();
        juce::Thread::sleep (30);
        frame.refresh();
        if (marks.isEmpty()) return true;
    }
    return false;
}
}

TEST_CASE ("the faces of instruments stand still until a note is played", "[ui][devices][faces]")
{
    for (const std::string type : instrumentFaces)
    {
        INFO (type);
        FaceBench b (type);
        ShownDevice device (b.view->state(), 1);
        for (int i = 0; i < 3; ++i) b.frame->refresh();
        PaintMarks marks (*b.frame);
        for (int i = 0; i < 5; ++i) b.frame->refresh();
        CHECK (marks.isEmpty());
        if (type == "rotary") continue;                     // which turns with its device, and nothing runs that here

        playUsual (device, type);
        b.frame->refresh();
        juce::Thread::sleep (20);
        b.frame->refresh();
        const auto marked = marks.take();
        CHECK_FALSE (marked.isEmpty());
        CHECK_FALSE (marked.containsRectangle (b.frame->getLocalBounds()));     // only what moves

        endNotes (device);
        CHECK (comesToRest (*b.frame, marks, 15000));
    }
}

TEST_CASE ("notes from while a drawing was hidden don't move it when it is back", "[ui][devices][faces]")
{
    FaceBench b ("kit");
    ShownDevice device (b.view->state(), 1);
    SoundingNotes notes (0.6);
    notes.update (device, 1.0);
    playNotes (device, { 36 });
    notes.update (device, 1.02);
    CHECK (notes.hasNew());
    playNotes (device, { 38 });
    CHECK_FALSE ((notes.update (device, 9.0) && notes.hasNew()));
    CHECK (std::ranges::none_of (notes.all(), [] (auto& n) { return n.key == 38; }));
    playNotes (device, { 38 });
    notes.update (device, 9.02);
    CHECK (notes.hasNew());
}

TEST_CASE ("each of several quick clicks reaches a drawing that is played", "[ui][devices][faces][kit]")
{
    FaceBench b ("kit");
    auto& pads = b.display<KitPads>();
    for (int clicks : { 1, 2, 3 })
    {
        const auto at = pads.areaOf (clicks).getCentre();
        pads.mouseDown (UiFixture::event (pads, at, at, juce::ModifierKeys::leftButtonModifier, clicks));
        CHECK (pads.chosen() == clicks);
        pads.mouseUp (UiFixture::event (pads, at, at));
    }
}

//==============================================================================
TEST_CASE ("only what a frame marks has to be painted", "[ui][devices][faces]")
{
    // With the settings that make things move furthest.
    const std::vector<std::pair<std::string, std::string>> cases { { "epiano", "d1.hardness = 0" }, { "epiano", "d1.model = 'Reed'\nd1.hardness = 100" }, { "mallet", "d1.hardness = 0" }, { "mallet", "d1.model = 'Vibraphone'\nd1.hardness = 100" },
        { "mallet", "d1.model = 'Kalimba'\nd1.position = 100" }, { "mallet", "d1.model = 'Church Bell'\nd1.position = 100" }, { "mallet", "d1.model = 'Harp'" }, { "mallet", "d1.model = 'Steel Drum'" }, { "kit", "" }, { "fm", "" }, { "organ", "" }, { "rotary", "" },
        { "wavetable", "device.connect(d1, 'Envelope 2', 'osc1.position', 80%)\nd1.filter1.on = on\ndevice.connect(d1, 'Envelope 2', 'filter1.cutoff', 3oct)" }, { "bass808", "d1.punch = 48" }, { "drum", "" }, { "sampler", "" }, { "instrument", "" } };
    for (auto& [type, settings] : cases)
    {
        INFO (type << " " << settings);
        FaceBench b (type);
        if (! settings.empty()) b.run (settings);
        ShownDevice device (b.view->state(), 1);
        Running running (device);
        b.frame->refresh();
        auto shown = pictureOf (*b.frame, 1.0f);
        PaintMarks marks (*b.frame);
        if (type == "kit") playNotes (device, { 36, 42, 49 }, 1.0f); else playNotes (device, { 60 }, 1.0f);

        bool hasMoved = false;
        for (int i = 0; i < 14; ++i)
        {
            running.next (2);
            b.frame->refresh();
            juce::Graphics g (shown);
            const auto area = marks.take();
            hasMoved = hasMoved || ! area.isEmpty();
            if (! area.isEmpty() && g.reduceClipRegion (area)) b.frame->paintEntireComponent (g, true);
            juce::Thread::sleep (13);
        }

        CHECK (hasMoved);
        const auto right = pictureOf (*b.frame, 1.0f);
        int wrong = 0;
        for (int y = 0; y < right.getHeight(); ++y)
            for (int x = 0; x < right.getWidth(); ++x)
            {
                const auto p = shown.getPixelAt (x, y), q = right.getPixelAt (x, y);
                if (std::abs (p.getRed() - q.getRed()) + std::abs (p.getGreen() - q.getGreen()) + std::abs (p.getBlue() - q.getBlue()) > 12) ++wrong;
            }
        CHECK (wrong == 0);
    }
}

//==============================================================================
TEST_CASE ("a drawbar is pulled by its grip", "[ui][devices][faces][organ]")
{
    FaceBench b ("organ");
    b.run ("d1.drawbar4 = 0");
    auto& bars = b.display<DrawbarDisplay>();
    const auto grip = [&] { return bars.gripOf (3).getCentre().toInt(); };
    const auto from = grip(), full = bars.gripOf (0).getCentre().toInt();       // which is pulled out all the way
    const auto revision = b.session.revision();
    UiFixture::drag (bars, from, { from.x, full.y });
    b.frame->refresh();
    CHECK (b.value ("drawbar4") == Approx (8).margin (0.1));
    CHECK (b.session.revision() == revision + 1);
    CHECK (std::abs (grip().y - full.y) <= 1);
}

TEST_CASE ("the switches of the organ choose percussion and vibrato", "[ui][devices][faces][organ]")
{
    FaceBench b ("organ");
    std::vector<ChoiceGrid*> grids;
    for (auto* child : b.face().getChildren()) if (auto* grid = dynamic_cast<ChoiceGrid*> (child)) grids.push_back (grid);
    REQUIRE (grids.size() == 2);

    for (auto* grid : grids)
    {
        ShownDevice device (b.view->state(), 1);
        const auto& choices = device.info (device.indexOf (grid->id)).choices;
        for (int i = (int) choices.size() - 1; i >= 0; --i)
        {
            INFO (grid->id << " " << choices[(std::size_t) i]);
            UiFixture::click (*grid, middleOf (grid->areaOf (i)));
            CHECK (b.value (grid->id) == (float) i);
        }
    }
}

TEST_CASE ("every key of the organ has one place", "[ui][devices][faces][organ]")
{
    FaceBench b ("organ");
    auto& keys = b.display<OrganKeys>();
    for (int key = 12; key <= 107; ++key)
    {
        const auto area = keys.areaOf (key);
        INFO (key);
        CHECK (keys.getLocalBounds().toFloat().contains (area));
        // Near the front, where no black key covers a white one.
        CHECK (keys.keyAt ({ area.getCentreX(), area.getBottom() - 2.0f }) == key);
    }

    ShownDevice device (b.view->state(), 1);
    PaintMarks marks (*b.frame);
    playNotes (device, { 60 });
    b.frame->refresh();
    const auto pressed = b.frame->getLocalArea (&keys, keys.areaOf (60).getSmallestIntegerContainer());
    CHECK (marks.take().getBounds().contains (pressed));
}

//==============================================================================
TEST_CASE ("pickup and hammer of the electric piano are moved in the drawing", "[ui][devices][faces][epiano]")
{
    FaceBench b ("epiano");
    auto& tine = b.display<TineDisplay>();
    const auto pickup = placeOf (tine, "Pickup");
    UiFixture::drag (tine, pickup, pickup.translated (20, 12));
    b.frame->refresh();
    CHECK (b.value ("pickupDistance") > 60.0f);
    CHECK (b.value ("pickupPosition") > 55.0f);
    CHECK (placeOf (tine, "Pickup").getDistanceFrom (pickup.translated (20, 12)) <= 2);

    const auto hammer = placeOf (tine, "Hammer");
    UiFixture::drag (tine, hammer, hammer.translated (0, -12));
    CHECK (b.value ("hardness") > 70.0f);
}

TEST_CASE ("the mallet is moved along every body and stays under the mouse", "[ui][devices][faces][mallet]")
{
    FaceBench b ("mallet");
    auto& strike = b.display<StrikeDisplay>();
    for (std::size_t model = 0; model < std::size (dsp::mallet::modelNames); ++model)
    {
        INFO (dsp::mallet::modelNames[model]);
        b.run ("d1.model = '" + std::string (dsp::mallet::modelNames[model]) + "'\nd1.position = 50\nd1.hardness = 50");
        const juce::String name (dsp::mallet::buildOf ((int) model).shape == dsp::mallet::Shape::string ? "Finger" : "Mallet");
        const auto from = placeOf (strike, name), to = from.translated (30, -10);
        UiFixture::drag (strike, from, to);
        b.frame->refresh();
        CHECK (b.value ("position") > 55.0f);
        CHECK (b.value ("hardness") > 55.0f);
        CHECK (placeOf (strike, name).getDistanceFrom (to) <= 2);
    }
}

TEST_CASE ("every instrument to strike can be chosen", "[ui][devices][faces][mallet]")
{
    FaceBench b ("mallet");
    auto& models = b.display<ChoiceGrid>();
    for (int i = (int) std::size (dsp::mallet::modelNames) - 1; i >= 0; --i)
    {
        INFO (dsp::mallet::modelNames[(std::size_t) i]);
        UiFixture::click (models, middleOf (models.areaOf (i)));
        CHECK (b.value ("model") == (float) i);
    }
}

//==============================================================================
TEST_CASE ("a click on a drum of the kit shows its settings", "[ui][devices][faces][kit]")
{
    FaceBench b ("kit");
    auto& pads = b.display<KitPads>();
    CHECK (pads.chosen() == 0);
    UiFixture::click (pads, pads.areaOf (2).getCentre());
    CHECK (pads.chosen() == 2);
    const auto shown = b.frame->settingsShown();
    CHECK (std::ranges::count (shown, std::string ("snare.snap")) == 1);
    CHECK (std::ranges::count (shown, std::string ("kick.snap")) == 0);

    // Every drum has a place of its own.
    for (int a = 0; a < (int) dsp::kit::numPads; ++a)
        for (int c = 0; c < a; ++c) CHECK_FALSE (pads.areaOf (a).intersects (pads.areaOf (c)));
}

TEST_CASE ("a drum lights up when it is hit, and goes out when another cuts it off", "[ui][devices][faces][kit]")
{
    FaceBench b ("kit");
    auto& pads = b.display<KitPads>();
    ShownDevice device (b.view->state(), 1);
    const int closed = dsp::kit::padForKey (42), open = dsp::kit::padForKey (46), kick = dsp::kit::padForKey (36);
    playNotes (device, { 46, 36 });
    b.frame->refresh();
    CHECK (pads.light (open) > 0.5f);
    CHECK (pads.light (kick) > 0.5f);
    CHECK (pads.light (closed) == 0.0f);

    playNotes (device, { 42 });
    b.frame->refresh();
    CHECK (pads.light (closed) > 0.5f);
    CHECK (pads.light (open) == 0.0f);
    CHECK (pads.light (kick) > 0.0f);
}

//==============================================================================
TEST_CASE ("the rotary speaker turns while it is played and then rests", "[ui][devices][faces][rotary]")
{
    FaceBench b ("rotary");
    ShownDevice device (b.view->state(), 1);
    b.run ("d1.speed = 'Fast'");
    Running running (device);
    PaintMarks marks (*b.frame);
    running.next (4);
    b.frame->refresh();
    CHECK_FALSE (marks.isEmpty());                          // the speed was only just chosen

    b.frame->refresh();
    marks.take();
    b.frame->refresh();
    CHECK (marks.isEmpty());                                // the device has not gone on
    playNotes (device, { 60 });
    running.next (4);
    b.frame->refresh();
    CHECK_FALSE (marks.isEmpty());
}

TEST_CASE ("the lever of the rotary speaker has a place for each speed", "[ui][devices][faces][rotary]")
{
    FaceBench b ("rotary");
    auto& lever = b.display<SpeedLever>();
    for (int choice : { 1, 2, 0 })
    {
        UiFixture::click (lever, lever.placeOf (choice));
        CHECK (b.value ("speed") == (float) choice);
    }
    // A pull from one end to the other is one step.
    const auto revision = b.session.revision();
    UiFixture::drag (lever, lever.placeOf (0), lever.placeOf (1));
    CHECK (b.value ("speed") == 1.0f);
    CHECK (b.session.revision() == revision + 1);
    CHECK (lever.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK (b.value ("speed") == 2.0f);

    CHECK (lever.placeOf (0).x < lever.placeOf (2).x);      // slow, stop, fast
    CHECK (lever.placeOf (2).x < lever.placeOf (1).x);
}

TEST_CASE ("the microphones of the rotary speaker stay under the mouse", "[ui][devices][faces][rotary]")
{
    FaceBench b ("rotary");
    b.run ("d1.width = 100\nd1.distance = 20");
    auto& cabinet = b.display<CabinetDisplay>();
    for (juce::Point<int> way : { juce::Point<int> (10, 0), { -10, 60 }, { -40, 20 } })
    {
        const auto from = placeOf (cabinet, "Right microphone"), to = from + way;
        INFO ("from " << from.toString() << " by " << way.toString());
        UiFixture::drag (cabinet, from, to);
        b.frame->refresh();
        CHECK (placeOf (cabinet, "Right microphone").getDistanceFrom (to) <= 2);
    }
}
