#include "FaceBench.h"
#include "devices/Catalog.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/displays/CompressorHistory.h"
#include "ui/devices/displays/HarmonyStage.h"
#include "ui/devices/displays/NeedleMeter.h"

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;

TEST_CASE ("in a panel of any height the controls of every device keep inside it and apart", "[ui][devices][faces]")
{
    for (auto& type : devices::catalog())
    {
        FaceBench b { std::string (type.id) };
        if (dynamic_cast<DeviceFace*> (b.frame->simplePage()) == nullptr) continue;
        DevicePanel panel (b.view->state(), *b.view->state().scene.device (1));
        for (int height : { DevicePanel::headerHeight + DeviceView::height, 380, 460, 540, 640, 1000 })
        {
            INFO (type.id << " at " << height);
            panel.setSize (panel.idealWidth(), height);
            panel.body()->refresh();
            daw::test::checkPlaces (panel);
        }
    }
}

TEST_CASE ("a meter lies above the history once it would be stretched beside it", "[ui][devices][faces]")
{
    FaceBench b ("character");
    DevicePanel panel (b.view->state(), *b.view->state().scene.device (1));
    auto& needle = *UiFixture::find<NeedleMeter> (panel);
    auto& history = *UiFixture::find<CompressorHistory> (panel);

    panel.setSize (panel.idealWidth(), 300);
    CHECK (needle.getX() > history.getRight());
    CHECK (needle.getHeight() == history.getHeight());

    panel.setSize (panel.idealWidth(), 640);
    CHECK (needle.getBottom() < history.getY());
    CHECK (needle.getWidth() == history.getWidth());
    CHECK (history.getHeight() > needle.getHeight());
}

TEST_CASE ("a high harmony shows every setting of its voices", "[ui][devices][faces][harmony]")
{
    FaceBench b ("harmony");
    DevicePanel panel (b.view->state(), *b.view->state().scene.device (1));
    const auto shows = [&] (const std::string& id)
    {
        std::vector<daw::test::PlacedControl> placed;
        daw::test::collectControls (panel, panel, placed);
        return std::ranges::count (placed, id, &daw::test::PlacedControl::id) == 1;
    };
    panel.setSize (panel.idealWidth(), 300);
    CHECK (shows ("voice1.level"));
    CHECK_FALSE (shows ("voice1.detune"));
    panel.setSize (panel.idealWidth(), 640);
    CHECK (shows ("voice1.level"));
    CHECK (shows ("voice4.detune"));
}
