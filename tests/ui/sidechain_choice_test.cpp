#include "FaceBench.h"
#include "devices/Catalog.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/eq/EqGraph.h"

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;

namespace
{
/** The one that can be seen, if there is any. */
SidechainChoice* shownChoice (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        if (auto* choice = dynamic_cast<SidechainChoice*> (child)) return choice;
        if (auto* within = shownChoice (*child)) return within;
    }
    return nullptr;
}
}

TEST_CASE ("every device that can listen to another track says so in the chain", "[ui][devices][faces][sidechain]")
{
    int seen = 0;
    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        FaceBench b { std::string (type.id) };
        if (! b.device().processor<dsp::Processor>()->hasSidechain()) continue;
        ++seen;
        if (type.id == "eq") UiFixture::find<EqGraph> (*b.frame)->addBand();       // each band listens by itself

        DevicePanel panel (b.view->state(), *b.view->state().scene.device (1));
        panel.setSize (panel.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
        panel.body()->refresh();
        auto* choice = shownChoice (panel);
        CHECK (choice != nullptr);
        if (choice != nullptr)
        {
            CHECK (choice->getWidth() >= 120);
            CHECK (choice->shownText().isNotEmpty());       // also in a song with only one track
        }
        daw::test::checkPlaces (panel);
    }
    CHECK (seen >= 8);
}

TEST_CASE ("choosing a track is all it takes to listen to it", "[ui][devices][faces][sidechain]")
{
    for (const auto& [type, setup, setting] : { std::tuple { "filter", "device.set(d1, 'envAmount=24')", "envSource" }, std::tuple { "eq", "device.set(d1, 'b1.on=on; b1.gain=3; b1.dynamicRange=-6')", "b1.detector" } })
    {
        INFO (type);
        FaceBench b (type);
        b.run ("track.add('Kick')");
        b.run (setup);
        DevicePanel panel (b.view->state(), *b.view->state().scene.device (1));
        panel.setSize (panel.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
        panel.body()->refresh();
        panel.body()->refresh();
        auto* choice = shownChoice (panel);
        REQUIRE (choice != nullptr);
        CHECK (choice->isEnabled());
        CHECK_FALSE (choice->isUsed());
        auto& menu = *UiFixture::find<Dropdown> (*choice);

        const auto revision = b.session.revision();
        menu.onChange (2);
        choice->refresh();
        CHECK (choice->isUsed());
        CHECK (b.value (setting) == 1.0f);
        CHECK (b.session.revision() == revision + 1);

        REQUIRE (b.session.undo());
        choice->refresh();
        CHECK (b.value (setting) == 0.0f);
        CHECK_FALSE (choice->isUsed());
    }
}
