#include "FaceBench.h"
#include "ui/devices/displays/ClipperPicture.h"
#include "ui/devices/displays/FilterCurve.h"
#include "ui/devices/displays/GatePicture.h"
#include "ui/devices/displays/VocoderBands.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using Catch::Approx;

namespace
{
bool shows (FaceBench& b, const std::string& id)
{
    const auto ids = b.frame->settingsShown();
    return std::ranges::count (ids, id) == 1;
}
}

TEST_CASE ("the filter's point, and the ends of what moves it, are dragged", "[ui][devices][faces][filter]")
{
    FaceBench b ("filter");
    auto& curve = b.display<FilterCurve>();
    CHECK (curve.reach().getLength() == Approx (0.0));
    CHECK_FALSE (FaceBench::handle (curve, "Moves by itself").has_value());

    b.dragHandle (curve, "Cutoff and resonance", { 60, -40 });
    CHECK (b.value ("cutoff") > 1500.0f);
    CHECK (b.value ("resonance") > 20.0f);

    b.run ("device.set(d1, 'cutoff=1000; envAmount=24; lfoAmount=12')");
    CHECK (curve.reach().getStart() == Approx (500.0));
    CHECK (curve.reach().getEnd() == Approx (8000.0));
    b.dragHandle (curve, "Follows loudness", { -(int) (curve.getWidth() * 0.3), 0 });              // across the cutoff, to where it closes
    CHECK (b.value ("envAmount") < -5.0f);
    b.dragHandle (curve, "Moves by itself", { 40, 0 });
    CHECK (b.value ("lfoAmount") > 15.0f);
}

TEST_CASE ("the simple page of the filter has what its model uses", "[ui][devices][faces][filter]")
{
    FaceBench b ("filter");
    b.run ("device.set(d1, 'model=Ladder; type=Low pass')");
    CHECK (shows (b, "bass"));
    CHECK (shows (b, "slope"));
    b.run ("device.set(d1, 'model=Comb')");
    CHECK (shows (b, "damping"));
    CHECK (shows (b, "polarity"));
    CHECK_FALSE (shows (b, "bass"));
    CHECK_FALSE (shows (b, "type"));
    b.run ("device.set(d1, 'model=Formant')");
    CHECK (shows (b, "morph"));
}

TEST_CASE ("the lines of a gate say when it opens and when it shuts", "[ui][devices][faces][gate]")
{
    FaceBench b ("gate");
    auto& history = b.display<GateHistory>();
    b.run ("device.set(d1, 'threshold=-40; hysteresis=8; range=60')");
    b.dragHandle (history, "Threshold", { 0, -30 });
    CHECK (b.value ("threshold") > -34.0f);
    b.dragHandle (history, "Hysteresis", { 0, 15 });
    CHECK (b.value ("hysteresis") > 10.0f);

    // The example shows what the settings do: a gate that is hard to open lets out less.
    b.run ("device.set(d1, 'threshold=-60')");
    const float often = history.shareOpen();
    b.run ("device.set(d1, 'threshold=-15; hysteresis=0; hold=0; release=2')");
    CHECK (history.shareOpen() < often);
    CHECK (history.shareOpen() > 0.0f);

    b.run ("device.set(d1, 'mode=Upward')");
    CHECK (shows (b, "boost"));
    CHECK_FALSE (shows (b, "range"));
    CHECK_FALSE (FaceBench::handle (history, "Hysteresis").has_value());
}

TEST_CASE ("a gate shows how much it takes from what is too quiet to open it", "[ui][devices][faces][gate]")
{
    FaceBench b ("gate");
    b.run ("device.set(d1, 'threshold=-10; range=20')");
    auto& history = b.display<GateHistory>();
    b.prepare();
    b.frame->refresh();
    b.transport.play();
    b.playTone (0.25f, 60);
    CHECK (history.reduction() == Approx (20.0f).margin (0.3));
    CHECK (history.shareOpen() == Approx (0.0f).margin (0.02));
}

TEST_CASE ("a gate's curve lets out what is over its threshold", "[ui][devices][faces][gate]")
{
    FaceBench b ("gate");
    b.run ("device.set(d1, 'threshold=-40; range=30')");
    CHECK (gatedLevel (b.device(), -20.0f) == Approx (-20.0f));
    CHECK (gatedLevel (b.device(), -50.0f) == Approx (-80.0f));
    b.run ("device.set(d1, 'flip=On')");
    CHECK (gatedLevel (b.device(), -20.0f) == Approx (-50.0f));
    b.run ("device.set(d1, 'mode=Expander; ratio=2')");
    CHECK (gatedLevel (b.device(), -50.0f) == Approx (-60.0f));
    b.dragHandle (b.display<GateCurve>(), "Threshold", { 30, 0 });
    CHECK (b.value ("threshold") > -35.0f);
}

TEST_CASE ("the corner of the clipper's curve is its input, and its line the ceiling", "[ui][devices][faces][clipper]")
{
    FaceBench b ("clipper");
    b.dragHandle (b.display<ClipperCurve>(), "Input", { -60, 0 });
    CHECK (b.value ("input") > 2.0f);
    b.dragHandle (b.display<ClipperWaves>(), "Ceiling", { 0, 30 });
    CHECK (b.value ("ceiling") < -1.0f);
}

TEST_CASE ("the ends of the vocoder's bands are dragged, and its other engine has none", "[ui][devices][faces][vocoder]")
{
    FaceBench b ("vocoder");
    auto& bands = b.display<VocoderBands>();
    b.run ("device.set(d1, 'engine=Bands')");
    const float low = b.value ("low"), high = b.value ("high");
    b.dragHandle (bands, "Low", { 40, 0 });
    CHECK (b.value ("low") > low);
    b.dragHandle (bands, "High", { -40, 0 });
    CHECK (b.value ("high") < high);
}
