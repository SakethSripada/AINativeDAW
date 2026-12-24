#include "FaceBench.h"
#include "ui/devices/displays/EchoHops.h"
#include "ui/devices/displays/ReverbSpace.h"
#include "ui/devices/displays/ReverbTail.h"
#include "ui/devices/faces/ParameterTiles.h"
#include "ui/devices/faces/TimeBox.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;
using Catch::Approx;

TEST_CASE ("the walls and the end of a reverb are moved in its picture", "[ui][devices][faces][reverb]")
{
    FaceBench b ("reverb");
    auto& space = b.display<ReverbSpace>();
    for (auto* mode : { "Room", "Hall", "Plate", "Ambient" })
    {
        INFO (mode);
        b.run (std::string ("device.set(d1, 'mode=") + mode + "; size=100; decay=2 s')");

        b.dragHandle (space, "Size", { -60, 0 });
        CHECK (b.value ("size") < 60.0f);
        CHECK (b.value ("size") > 25.0f);

        // Farther from the eye is later.
        b.dragHandle (space, "Decay", { 20, -4 });
        CHECK (b.value ("decay") > 2.5f);
        b.dragHandle (space, "Decay", { -40, 8 });
        CHECK (b.value ("decay") < 2.0f);
    }

    b.run ("device.set(d1, 'freeze=On')");
    CHECK_FALSE (FaceBench::handle (space, "Decay").has_value());
}

TEST_CASE ("lows and highs of a reverb are set where they die", "[ui][devices][faces][reverb]")
{
    FaceBench b ("reverb");
    b.frame->setPage (Page::full);
    b.frame->refresh();
    auto& tail = b.display<ReverbTail>();
    b.run ("device.set(d1, 'decay=2 s; lowDecay=1.5; highDecay=0.5')");
    b.dragHandle (tail, "Low decay", { -30, 0 });
    CHECK (b.value ("lowDecay") < 1.4f);
    b.dragHandle (tail, "High decay", { 20, 0 });
    CHECK (b.value ("highDecay") > 0.6f);
    b.dragHandle (tail, "Predelay", { 20, 0 });
    CHECK (b.value ("predelay") > 100.0f);
    b.dragHandle (tail, "Decay", { 20, 0 });
    CHECK (b.value ("decay") > 2.0f);
}

TEST_CASE ("it is silent once the longest part of a reverb has died", "[ui][devices][faces][reverb]")
{
    FaceBench b ("reverb");
    b.run ("device.set(d1, 'decay=2 s; predelay=100 ms; lowDecay=1')");
    CHECK (ReverbSpace::secondsUntilSilent (b.device(), 120.0) == Approx (2.1).margin (0.001));
    b.run ("device.set(d1, 'lowDecay=2')");
    CHECK (ReverbSpace::secondsUntilSilent (b.device(), 120.0) == Approx (4.1).margin (0.001));
    b.run ("device.set(d1, 'lowDecay=1; shimmer=100; predelaySync=On; predelayNote=1/8')");
    CHECK (ReverbSpace::secondsUntilSilent (b.device(), 120.0) == Approx (0.25 + 2.0 * 5.0).margin (0.01));
}

TEST_CASE ("a sound lights up the space of a reverb and the echoes of a delay", "[ui][devices][faces][reverb][delay]")
{
    const auto check = [] (FaceBench& b, auto& display)
    {
        b.prepare();
        b.frame->refresh();
        CHECK_FALSE (display.isLit());
        b.transport.play();
        b.playTone (0.5f, 4);
        CHECK (display.isLit());
    };

    FaceBench reverb ("reverb"), delay ("delay");
    check (reverb, reverb.display<ReverbSpace>());
    check (delay, delay.display<EchoHops>());
}

TEST_CASE ("a tile chooses the kind of space", "[ui][devices][faces][reverb]")
{
    FaceBench b ("reverb");
    auto& tiles = *UiFixture::find<ParameterTiles> (*b.frame);
    for (int i = 0; i < 4; ++i)
    {
        UiFixture::click (tiles, tiles.tile (i).getCentre());
        b.frame->refresh();
        CHECK (b.value ("mode") == (float) i);
    }
}

TEST_CASE ("echoes are dragged to note lengths in time, and to any time without", "[ui][devices][faces][delay]")
{
    FaceBench b ("delay");
    auto& hops = b.display<EchoHops>();
    for (auto* mode : { "Stereo", "Ping-pong" })
    {
        INFO (mode);
        b.run (std::string ("device.set(d1, 'mode=") + mode + "; sync=On; leftNote=1/8; rightNote=1/4; feedback=50')");
        b.dragHandle (hops, "Left time", { 90, 0 });
        CHECK (b.value ("leftNote") > (float) dsp::noteLengthIndex ("1/8"));
        b.dragHandle (hops, "Right time", { -60, 0 });
        CHECK (b.value ("rightNote") < (float) dsp::noteLengthIndex ("1/4"));

        b.run ("device.set(d1, 'sync=Off; leftTime=300 ms; rightTime=400 ms')");
        b.dragHandle (hops, "Left time", { 15, 0 });
        CHECK (b.value ("leftTime") > 305.0f);
        CHECK (b.value ("leftTime") < 420.0f);
        b.dragHandle (hops, "Right time", { -15, 0 });
        CHECK (b.value ("rightTime") < 395.0f);

        b.dragHandle (hops, "Feedback", { 0, -20 });
        CHECK (b.value ("feedback") == Approx (70).margin (3));

        // From nothing it can be pulled up again.
        b.run ("device.set(d1, 'feedback=0')");
        b.dragHandle (hops, "Feedback", { 0, -20 });
        CHECK (b.value ("feedback") > 15.0f);
    }
}

TEST_CASE ("a time is close to the note that it is nearest to", "[ui][devices][faces][delay]")
{
    CHECK (EchoHops::nearestNote (0.5, 120.0) == dsp::noteLengthIndex ("1/4"));
    CHECK (EchoHops::nearestNote (0.38, 120.0) == dsp::noteLengthIndex ("1/8D"));
    CHECK (EchoHops::nearestNote (0.0, 120.0) == dsp::noteLengthIndex ("1/64T"));
    CHECK (EchoHops::nearestNote (60.0, 120.0) == dsp::noteLengthIndex ("2/1D"));
}

TEST_CASE ("the large times of a delay step with their arrows and change with sync", "[ui][devices][faces][delay]")
{
    FaceBench b ("delay");
    const auto boxOf = [&] (const std::string& id)
    {
        TimeBox* found = nullptr;
        for (auto* child : b.frame->simplePage()->getChildren())
            if (auto* box = dynamic_cast<TimeBox*> (child); box != nullptr && box->isVisible() && box->id == id) found = box;
        return found;
    };

    REQUIRE (boxOf ("leftNote") != nullptr);
    CHECK (boxOf ("leftTime") == nullptr);
    auto& field = *boxOf ("leftNote")->getChildComponent (0);
    const float before = b.value ("leftNote");
    UiFixture::click (field, { field.getWidth() - 8, field.getHeight() / 2 });
    CHECK (b.value ("leftNote") == before + 1.0f);
    UiFixture::click (field, { 8, field.getHeight() / 2 });
    CHECK (b.value ("leftNote") == before);

    b.run ("device.set(d1, 'sync=Off')");
    CHECK (boxOf ("leftNote") == nullptr);
    REQUIRE (boxOf ("rightTime") != nullptr);
}

TEST_CASE ("places among the echoes are counted in the meter of the song", "[ui][devices][faces][delay]")
{
    CHECK (EchoHops::placeText (0, { 4, 4 }) == "1.1");
    CHECK (EchoHops::placeText (5, { 4, 4 }) == "2.2");
    CHECK (EchoHops::placeText (5, { 3, 4 }) == "2.3");
    CHECK (EchoHops::placeText (4, { 6, 8 }) == "2.3");
}

TEST_CASE ("the end of a long reverb can be set to a second", "[ui][devices][faces][reverb]")
{
    FaceBench b ("reverb");
    auto& space = b.display<ReverbSpace>();
    b.run ("device.set(d1, 'decay=12 s')");
    b.dragHandle (space, "Decay", { 3, 0 });
    CHECK (b.value ("decay") > 12.2f);
    CHECK (b.value ("decay") < 14.0f);
}
