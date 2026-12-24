#include "FaceBench.h"
#include "Rack.h"
#include "devices/DevicePlugin.h"
#include "dsp/devices/fm/FmAlgorithms.h"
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

TEST_CASE_METHOD (FmRack, "every ready algorithm fits into its picture, with what is heard at the right", "[ui][devices][fm]")
{
    for (auto& algorithm : dsp::fm::algorithms())
    {
        INFO (algorithm.name);
        REQUIRE (session.run ("device.algorithm(d1, '" + std::string (algorithm.name) + "')", {}));
        frame();

        float rightmost = 0.0f;
        for (int i = 0; i < dsp::fm::numOperators; ++i)
        {
            const auto place = picture().placeOf (i);
            const float half = picture().sizeOf (i) * 0.5f;
            INFO ("operator " << i + 1);
            CHECK (picture().getLocalBounds().toFloat().contains (juce::Rectangle<float> (2.0f * half, 2.0f * half).withCentre (place)));
            if (value (1, "op" + std::to_string (i + 1) + ".on") < 0.5f) continue;
            rightmost = juce::jmax (rightmost, place.x);
            for (int other = 0; other < i; ++other)
                if (value (1, "op" + std::to_string (other + 1) + ".on") > 0.5f) CHECK (place.getDistanceFrom (picture().placeOf (other)) >= half + picture().sizeOf (other) * 0.5f);
        }
        CHECK (picture().placeOf (0).x == rightmost);       // the first is heard in all of them
    }
}

TEST_CASE ("a source of the FM synth is dragged onto a knob, and a click shows its settings", "[ui][devices][fm]")
{
    test::FaceBench b ("fm");
    auto& face = dynamic_cast<FmFace&> (b.face());
    auto& chip = face.strip().chip (dsp::polysynth::source::lfo);
    auto& panel = b.display<OperatorPanel>();
    ParameterKnob* ratio = nullptr;
    for (auto* child : panel.getChildren()) if (auto* knob = dynamic_cast<ParameterKnob*> (child); knob != nullptr && knob->id == "op1.ratio") ratio = knob;
    REQUIRE (ratio != nullptr);

    const auto text = [&] { return dynamic_cast<devices::DevicePlugin&> (b.plugin()).dataText (dsp::polysynth::text::connections); };
    CHECK (text().empty());
    const auto revision = b.session.revision();
    UiFixture::drag (chip, { 4, 4 }, chip.getLocalPoint (ratio, ratio->getLocalBounds().getCentre()));
    CHECK_FALSE (text().empty());
    CHECK (b.session.revision() == revision + 1);

    // Given up, it connects nothing.
    const auto before = text();
    UiFixture::drag (chip, { 4, 4 }, chip.getLocalPoint (&panel, juce::Point<int> (40, 380)), juce::ModifierKeys::leftButtonModifier, false);
    CHECK (b.frame->cancelDrag());
    CHECK (text() == before);

    chip.onChoose();
    CHECK (b.frame->page() == Page::full);
    const auto shown = b.frame->settingsShown();
    CHECK (std::ranges::count (shown, std::string ("lfo1.rate")) == 1);
}

TEST_CASE_METHOD (FmRack, "the picture says when many connections allow fewer notes than are set", "[ui][devices][fm]")
{
    auto& device = dynamic_cast<devices::DevicePlugin&> (*session.project().device (1));
    const auto limit = [&]
    {
        // Preparing gives the device its settings, as playing would.
        device.baseClassInitialise ({ {}, 48000.0, 512 });
        picture().refresh();
        device.baseClassDeinitialise();
        return picture().noteLimit();
    };

    REQUIRE (session.run ("d1.voices = 32", {}));
    CHECK (limit() == 0);

    std::string script;
    for (int to = 1; to <= 8; ++to)
    {
        const auto op = "d1.op" + std::to_string (to);
        script += op + ".on = On\n" + op + ".feedback = 20\n";
        for (int by = 1; by <= 8; ++by) if (by != to) script += op + ".from" + std::to_string (by) + " = 20\n";
    }
    REQUIRE (session.run (script, {}));
    CHECK (limit() > 6);
    CHECK (limit() < 32);
}
