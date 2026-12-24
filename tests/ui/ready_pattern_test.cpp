#include "Rack.h"
#include "ui/support/PatternActions.h"

using namespace daw;
using namespace daw::ui;
using daw::test::Rack;

namespace
{
struct DrumRack : Rack
{
    DrumRack() : Rack ("sound.use('Dry Funk Kit', on=a)\nsound.use('Pure Sub', on=b)") {}
};
}

TEST_CASE_METHOD (DrumRack, "a ready pattern goes on the selected track if that suits it", "[ui][ready]")
{
    PatternActions actions (view->state());
    CHECK (actions.readyMenu (0).getNumItems() == 4);
    const auto tracks = view->state().scene.trackList().size();

    view->state().selectTrack (1);
    actions.useReady ("Funk Beat", 0);
    CHECK (view->state().scene.trackList().size() == tracks);
    const auto* beat = view->state().scene.pattern (view->state().selection.pattern());
    REQUIRE (beat != nullptr);
    CHECK (beat->owner == 1);
    CHECK (beat->name == "Funk Beat");

    // A bass line has nothing to do with drums, so it gets a track of its own.
    actions.useReady ("Funk Bass Line", 0);
    CHECK (view->state().scene.trackList().size() == tracks + 1);
    CHECK (session.undo());

    view->state().selectTrack (2);
    actions.useReady ("Funk Bass Line", 3 * view->state().scene.bar() + 5);
    CHECK (view->state().scene.trackList().size() == tracks);
    CHECK (view->state().scene.clipList().back().start == 3 * view->state().scene.bar());
}
