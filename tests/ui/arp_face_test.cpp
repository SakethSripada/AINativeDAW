#include "FaceBench.h"
#include "dsp/control/TempoSync.h"
#include "ui/devices/faces/ArpFace.h"
#include <catch2/catch_approx.hpp>
#include <set>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
std::string patternOf (FaceBench& b)            { b.frame->refresh(); return b.device().builtIn()->dataText (0); }
}

TEST_CASE ("the arpeggiator shows the notes that it plays for a chord", "[ui][devices][faces][arp]")
{
    FaceBench b ("arp");
    auto& notes = b.display<ArpNotes>();
    b.run ("device.set(d1, 'order=Up; octaves=1; rate=1/16; pattern=x x x x')");
    REQUIRE (notes.notes().size() >= 16);
    for (std::size_t i = 0; i < 6; ++i)
    {
        CHECK (notes.notes()[i].pitch == std::array { 60.0f, 63.0f, 67.0f }[i % 3]);
        CHECK (notes.notes()[i].start == Approx ((double) i * 0.25).margin (0.01));
    }

    b.run ("device.set(d1, 'octaves=2')");
    std::set<float> pitches;
    for (auto& n : notes.notes()) pitches.insert (n.pitch);
    CHECK (pitches.size() == 6);
}

TEST_CASE ("on the full page a step is chosen first and then changed", "[ui][devices][faces][arp]")
{
    FaceBench b ("arp");
    b.run ("device.set(d1, 'pattern=x x x x')");
    b.frame->setPage (Page::full);
    b.frame->refresh();
    auto& steps = b.display<ArpNotes>().pattern();

    UiFixture::click (steps, steps.cell (2).getCentre());
    CHECK (patternOf (b) == "x x x x");
    CHECK (steps.chosen() == 2);
    UiFixture::click (steps, steps.cell (2).getCentre());
    CHECK (patternOf (b) == "x x - x");

    auto& row = *UiFixture::find<ArpStepRow> (*b.frame);
    auto& kinds = *UiFixture::find<Segmented> (row);
    kinds.onChange (2);                                     // one key
    CHECK (patternOf (b) == "x x 1 x");

    // A drag of a setting is one step back.
    const auto revision = b.session.revision();
    auto* velocity = row.getChildComponent (3);
    UiFixture::drag (*velocity, { velocity->getWidth() / 2, 10 }, { velocity->getWidth() / 2 - 25, 10 });
    CHECK (patternOf (b).starts_with ("x x 1!"));
    CHECK (b.session.revision() == revision + 1);
}

TEST_CASE ("the speed goes on by even lengths and can be dotted or a triplet", "[ui][devices][faces][arp]")
{
    FaceBench b ("arp");
    TimeBox* box = nullptr;
    for (auto* child : b.frame->simplePage()->getChildren()) if (auto* t = dynamic_cast<TimeBox*> (child); t != nullptr && t->isVisible()) box = t;
    REQUIRE (box != nullptr);
    CHECK (box->id == "rate");
    auto& field = *box->getChildComponent (0);
    UiFixture::click (field, { field.getWidth() - 8, field.getHeight() / 2 });
    CHECK (b.value ("rate") == (float) dsp::noteLengthIndex ("1/8"));

    Segmented* feel = nullptr;
    for (auto* child : b.frame->simplePage()->getChildren()) if (auto* s = dynamic_cast<Segmented*> (child)) feel = s;
    REQUIRE (feel != nullptr);
    feel->onChange (1);
    CHECK (b.value ("rate") == (float) dsp::noteLengthIndex ("1/8D"));
    feel->onChange (2);
    CHECK (b.value ("rate") == (float) dsp::noteLengthIndex ("1/8T"));
    CHECK (ArpNotes::stepsPerBeat (b.device(), 120.0) == Approx (3.0));

    b.run ("device.set(d1, 'free=On; speed=8')");
    CHECK (ArpNotes::stepsPerBeat (b.device(), 120.0) == Approx (4.0));
    CHECK_FALSE (box->isVisible());
}

TEST_CASE ("steps can be removed while a later one sounds", "[ui][devices][faces][arp]")
{
    FaceBench b ("arp");
    b.run ("device.set(d1, 'pattern=x x x x; rate=1/16')");
    b.prepare();
    b.transport.play();
    int block = 0;
    while (b.device().meter (0) < 4.0f && ++block < 200) b.playTone (0.0f, 1);
    REQUIRE (b.device().meter (0) == 4.0f);
    b.run ("device.set(d1, 'pattern=x x')");                // the device is still at the fourth
    CHECK (b.display<ArpNotes>().pattern().pattern().size() == 2);
}

TEST_CASE ("every setting of a step can be written in the pattern", "[ui][devices][faces][arp]")
{
    FaceBench b ("arp");
    b.run ("device.set(d1, 'pattern=1 x')");
    b.frame->setPage (Page::full);
    b.frame->refresh();
    auto& row = *UiFixture::find<ArpStepRow> (*b.frame);
    for (int i = 1; i <= 5; ++i)
        for (int by : { -400, 400 })
        {
            INFO (i << " by " << by);
            auto* bar = dynamic_cast<SliderBar*> (row.getChildComponent (i));
            REQUIRE (bar != nullptr);
            UiFixture::drag (*bar, { bar->getWidth() / 2, 10 }, { bar->getWidth() / 2 + by, 10 });
            b.frame->refresh();
            const auto range = bar->spec().range;
            CHECK (bar->getValue() == Approx (by < 0 ? range.start : range.end));
        }
}
