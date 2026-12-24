#include "Rack.h"
#include "ui/devices/faces/FmFace.h"

using namespace daw;
using namespace daw::ui;
using daw::test::Rack;
using daw::test::UiFixture;

namespace
{
struct FmRack : Rack
{
    FmRack() : Rack ("d = device.add(a, 'fm')\ndevice.algorithm(d, 'Two pairs')") {}

    FmFace& synth()                         { return dynamic_cast<FmFace&> (body (1)); }
    AlgorithmDisplay& picture()             { return synth().algorithm(); }
    juce::Point<int> at (int number)        { return picture().placeOf (number - 1).toInt(); }
};
}

TEST_CASE_METHOD (FmRack, "sound runs from left to right in the picture of an algorithm", "[ui][devices][fm]")
{
    CHECK (at (2).x < at (1).x);
    CHECK (at (4).x < at (3).x);
    CHECK (at (1).x == at (3).x);
    CHECK (at (1).y != at (3).y);
    CHECK (at (5).y > juce::jmax (at (1).y, at (3).y));     // those that are off wait below
}

TEST_CASE_METHOD (FmRack, "operators are connected, heard and switched on by dragging", "[ui][devices][fm]")
{
    const auto revision = session.revision();
    drag (picture(), at (4), at (1));
    frame();
    CHECK (value (1, "op1.from4") > 0.0f);
    CHECK (session.revision() == revision + 1);

    drag (picture(), at (4), at (1));                       // there already
    CHECK (session.revision() == revision + 1);

    drag (picture(), at (5), at (2));
    frame();
    CHECK (value (1, "op5.on") > 0.5f);
    CHECK (value (1, "op2.from5") > 0.0f);
    REQUIRE (session.undo());
    frame();
    CHECK (value (1, "op5.on") < 0.5f);

    drag (picture(), at (4), { picture().getWidth() - 4, at (4).y });
    frame();
    CHECK (value (1, "op4.output") > 0.0f);
}

TEST_CASE_METHOD (FmRack, "the dot on a line sets how much, and a click chooses who is edited", "[ui][devices][fm]")
{
    const auto middle = (at (2) + at (1)) / 2;
    const float before = value (1, "op1.from2");
    drag (picture(), middle, middle.translated (0, -20));
    CHECK (value (1, "op1.from2") > before + 20);

    click (picture(), at (4));
    CHECK (picture().chosen() == 3);
}

TEST_CASE_METHOD (FmRack, "an algorithm from the menu keeps the amounts that are set", "[ui][devices][fm]")
{
    REQUIRE (session.run ("d1.op1.from2 = 71\ndevice.algorithm(d1, 'stack of three')", {}));
    CHECK (value (1, "op1.from2") == 71.0f);
    CHECK (value (1, "op2.from3") > 0.0f);
    CHECK (value (1, "op4.on") < 0.5f);
    CHECK_FALSE (session.run ("device.algorithm(d1, 'spaghetti')", {}));
}

TEST_CASE_METHOD (FmRack, "operators in one line keep outputs of their own", "[ui][devices][fm]")
{
    REQUIRE (session.run ("device.algorithm(d1, 'stack of three')\nd1.op2.output = 50\nd1.op3.output = 50", {}));
    frame();

    std::set<int> seen;
    const int x = picture().getWidth() - 30;
    for (int y = 0; y < picture().getHeight(); ++y)
        for (int i = 1; i <= 3; ++i)
            if (picture().hintAt ({ x, y }, {}).subject == "Output of " + juce::String (i)) seen.insert (i);
    CHECK (seen == std::set<int> { 1, 2, 3 });
}

TEST_CASE_METHOD (FmRack, "an operator is as large as it is strong, and its rim sets that", "[ui][devices][fm]")
{
    REQUIRE (session.run ("d1.op1.level = 0\nd1.op2.level = -40", {}));
    frame();
    CHECK (picture().sizeOf (1) < picture().sizeOf (0) - 4.0f);

    const auto rim = picture().placeOf (1).getPointOnCircumference (picture().sizeOf (1) * 0.5f + 1.5f, 0.85f).toInt();
    REQUIRE (picture().hintAt (rim, {}).subject == "Level of 2");
    drag (picture(), rim, rim.translated (0, -40));
    frame();
    CHECK (value (1, "op2.level") > -30.0f);
    CHECK (value (1, "op2.feedback") == 0.0f);                 // which taking hold of the middle would have made
}

TEST_CASE ("an operator is as open as its envelope", "[ui][devices][fm]")
{
    UiFixture ui ("t = track.add('One')\nd = device.add(t, 'fm')\nd.op1.attack = 0.1\nd.op1.decay = 1\nd.op1.break = -30\nd.op1.slope = 1\nd.op1.sustain = -60\nd.op1.release = 2");
    REQUIRE (ui.problem.empty());
    ShownDevice device (ui.view->state(), 1);
    const auto at = [&] (double age, double sinceRelease = 0.0) { return operatorLevel (device, 0, { .key = 60, .velocity = 1.0f, .age = age, .sinceRelease = sinceRelease }); };
    CHECK (at (0.0) < 0.05f);
    CHECK (at (0.11) > 0.95f);
    CHECK (std::abs (at (1.10) - 0.5f) < 0.05f);
    CHECK (at (3.0) < 0.01f);
    CHECK (at (1.6, 1.4) < at (0.2));                       // let go early on
}
