#include "FaceBench.h"
#include "ui/devices/displays/MultibandGraph.h"
#include "ui/devices/displays/PitchTrace.h"
#include "ui/devices/faces/MultibandFace.h"
#include <algorithm>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;

TEST_CASE ("the simple page of the multiband shows the chosen band", "[ui][devices][faces][multiband]")
{
    FaceBench b ("multiband");
    auto& graph = b.display<MultibandGraph>();
    const auto shows = [&] (const std::string& id) { const auto ids = b.frame->settingsShown(); return std::ranges::count (ids, id) == 1; };
    CHECK (shows ("b2.threshold"));
    CHECK (shows ("b2.sidechain"));
    UiFixture::click (graph, { graph.getWidth() - 40, graph.getHeight() / 2 });
    b.frame->refresh();
    CHECK (shows ("b3.threshold"));
    CHECK_FALSE (shows ("b2.threshold"));

    b.run ("device.set(d1, 'bands=2')");
    CHECK (shows ("b2.threshold"));

    // What it has for one band is as near for the others.
    const auto& face = dynamic_cast<MultibandFace&> (*b.frame->simplePage());
    const auto shown = b.frame->settingsShown();
    CHECK (face.isOnSimplePage ("b5.ratio", shown));
    CHECK_FALSE (face.isOnSimplePage ("split1", shown));
}

TEST_CASE ("the chosen band's threshold and the lines between bands are dragged", "[ui][devices][faces][multiband]")
{
    FaceBench b ("multiband");
    b.run ("device.set(d1, 'split1=200; split2=2000; b2.threshold=-20; b2.lowRatio=2; b2.lowThreshold=-50')");
    auto& graph = b.display<MultibandGraph>();
    b.dragHandle (graph, "Threshold", { 0, 20 });
    CHECK (b.value ("b2.threshold") < -24.0f);
    b.dragHandle (graph, "Low threshold", { 0, -15 });
    CHECK (b.value ("b2.lowThreshold") > -48.0f);
    b.dragHandle (graph, "Split 1", { -40, 0 });
    CHECK (b.value ("split1") < 170.0f);
    b.dragHandle (graph, "Split 2", { 40, 0 });
    CHECK (b.value ("split2") > 2300.0f);
}

TEST_CASE ("a key of the piano beside the melody leaves its note out", "[ui][devices][faces][tune]")
{
    FaceBench b ("tune");
    b.run ("device.set(d1, 'follow=Off; root=C; scale=Major')");
    auto& trace = b.display<PitchTrace>();
    UiFixture::click (trace, { 10, trace.rowOf (64.0f) });
    b.frame->refresh();
    CHECK (b.value ("noteE") == 0.0f);
    UiFixture::click (trace, { 10, trace.rowOf (64.0f) });
    CHECK (b.value ("noteE") == 1.0f);
    UiFixture::click (trace, { 10, trace.rowOf (61.0f) });          // not in the key
    CHECK (b.value ("noteCs") == 1.0f);
}
