#include "UiFixture.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Knob.h"
#include "ui/support/WheelTurn.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr float point = 1.0f / 512.0f, oneNotch = (float) WheelSteps::notch;

juce::MouseWheelDetails notch (float up, bool isReversed = false)       { return { 0.0f, isReversed ? -up : up, isReversed, false, false }; }
juce::MouseWheelDetails touch (float points, bool isInertial = false)   { return { 0.0f, points * point, false, true, isInertial }; }
}

TEST_CASE ("a turn of the wheel has a side for content and one for values", "[ui][wheel]")
{
    // With natural scrolling the system hands over turned deltas, and says so.
    const WheelTurn usual ({ 0.1f, 0.25f, false, false, false }), natural ({ -0.1f, -0.25f, true, false, false });
    CHECK (usual.up == natural.up);
    CHECK (usual.down == -natural.down);
    CHECK (usual.right == -natural.right);
    CHECK_THAT (WheelTurn ({ -0.3f, 0.0f, false, false, false }).up, WithinAbs (-0.3, 1e-6));    // Shift turns a wheel sideways on the Mac
}

TEST_CASE ("steps of a wheel are one for a notch and one for some points of a touchpad", "[ui][wheel]")
{
    WheelSteps steps (12.0, WheelSteps::Notches::whole);
    CHECK (steps.next (notch (0.05f)) == 1);
    CHECK (steps.next (notch (-0.8f)) == -1);
    CHECK (steps.next (notch (0.2f, true)) == 1);

    int sum = 0;
    for (int i = 0; i < 24; ++i) sum += steps.next (touch (1.5f));
    CHECK (sum == 3);
    CHECK (steps.next (touch (100.0f, true)) == 0);
}

TEST_CASE ("where the system measures the wheel, parts of a notch add up to one", "[ui][wheel]")
{
    // On Windows, fine wheels and touchpads send many small turns that aren't marked as smooth.
    WheelSteps steps (12.0, WheelSteps::Notches::measured);
    CHECK (steps.next (notch (oneNotch)) == 1);
    CHECK (steps.next (notch (-2.0f * oneNotch)) == -2);

    int sum = 0;
    for (int i = 0; i < 10; ++i) sum += steps.next (notch (0.02f));
    CHECK (sum == 0);
    for (int i = 0; i < 40; ++i) sum += steps.next (notch (oneNotch / 20.0f));
    CHECK (sum == 2);
    CHECK (steps.next (touch (13.0f)) == 1);
}

TEST_CASE ("a dropdown goes one choice for a notch, and not on by itself after a touchpad was let go", "[ui][wheel]")
{
    LookAndFeel theme;
    Dropdown choice { "Grid" };
    choice.setItems ({ { 1, "A" }, { 2, "B" }, { 3, "C" }, { 4, "D" } });
    choice.setSelected (1);
    const auto turn = [&] (juce::MouseWheelDetails d) { choice.mouseWheelMove (test::UiFixture::event (choice, {}, {}, 0), d); };

    turn (notch (-oneNotch));
    CHECK (choice.getSelected() == 2);
    turn (notch (-oneNotch));                       // at once, without a pause in between
    CHECK (choice.getSelected() == 3);
    turn (notch (oneNotch));
    CHECK (choice.getSelected() == 2);
    for (int i = 0; i < 10; ++i) turn (touch (-40.0f, true));
    CHECK (choice.getSelected() == 2);
    turn (touch (-13.0f));
    CHECK (choice.getSelected() == 3);
}

TEST_CASE ("one turn of the wheel is one edit, which the shared clock ends", "[ui][wheel]")
{
    LookAndFeel theme;
    Knob knob (ValueSpec::level ("Level"), Knob::Size::normal);
    knob.setSize (40, 40);
    knob.setValue (-20.0);
    int begun = 0, kept = 0;
    knob.onBegin = [&] { ++begun; };
    knob.onEnd = [&] (bool shouldKeep) { kept += shouldKeep; };
    const auto turn = [&] { knob.mouseWheelMove (test::UiFixture::event (knob, {}, {}, 0), notch (0.25f)); };
    const auto wait = [] (double seconds) { for (double t = 0.0; t < seconds; t += 0.05) test::UiFixture::frame (0.05); };

    turn();
    const double once = knob.getValue();
    CHECK (once > -20.0);
    wait (0.3);
    turn();
    wait (0.3);
    CHECK (begun == 1);
    CHECK (kept == 0);
    wait (0.3);
    CHECK (kept == 1);

    turn();
    CHECK (begun == 2);
    ValueControl::finishWheelEdit();
    CHECK (kept == 2);
    wait (1.0);
    CHECK (kept == 2);

    // One that goes away in the middle leaves nothing behind on the clock.
    { Knob gone (ValueSpec::level ("Gone"), Knob::Size::normal); gone.mouseWheelMove (test::UiFixture::event (gone, {}, {}, 0), notch (0.25f)); }
    wait (1.0);
}
