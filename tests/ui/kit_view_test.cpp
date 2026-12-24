#include "Rack.h"
#include "ui/devices/views/KitView.h"

using namespace daw;
using namespace daw::ui;
using daw::test::Rack;

namespace { struct KitRack : Rack { KitRack() : Rack ("") {} }; }

TEST_CASE_METHOD (KitRack, "a click on a drum of the kit shows its settings", "[ui][devices][kit]")
{
    REQUIRE (session.run ("sound.use('Dry Funk Kit', on=t1)", {}));
    frame();
    const auto device = view->state().scene.devicesOn (1).front().number;
    auto& kit = dynamic_cast<KitView&> (body (device));
    CHECK (kit.pads().chosen() == 0);

    click (kit.pads(), kit.pads().areaOf (2).getCentre());
    CHECK (kit.pads().chosen() == 2);

    // Every drum has a place of its own.
    for (int a = 0; a < (int) dsp::kit::numPads; ++a)
        for (int b = 0; b < a; ++b) CHECK_FALSE (kit.pads().areaOf (a).intersects (kit.pads().areaOf (b)));
}
