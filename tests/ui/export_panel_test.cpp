#include "UiFixture.h"
#include "ui/shell/ExportPanel.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

namespace
{
template <class Control>
Control* findControl (juce::Component& parent, const juce::String& title)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* control = dynamic_cast<Control*> (child); control != nullptr && control->getTitle() == title) return control;
        if (auto* control = findControl<Control> (*child, title)) return control;
    }

    return nullptr;
}
}

TEST_CASE ("the export panel offers what there is and starts what was chosen", "[ui]")
{
    test::UiFixture ui { "k = track.add('Bass'); clip.add(k, at=1, len=8bar, notes='1')" };
    auto& workspace = ui.view->state();
    REQUIRE (ExportPanel::rangesIn (workspace, {}).size() == 1);
    CHECK (ExportPanel::rangesIn (workspace, {}).front().name == "Whole song, bar 1 to 9");

    ui.transport.setLoopRange ({ 0, 4 * 15360 });
    auto ranges = ExportPanel::rangesIn (workspace, ui::TimeRange { 15360, 2 * 15360 });
    REQUIRE (ranges.size() == 3);
    CHECK (ranges[1].name == "Loop, bar 1 to 5");
    CHECK (ranges[2].name == "Selection, bar 2 to 3");

    Exporter exporter;
    std::vector<ExportOptions> started;
    ExportPanel::Host host;
    host.start = [&] (const ExportOptions& o) -> Status { started.push_back (o); return Error { "the disk is full" }; };

    ExportOptions options;
    options.file = juce::File ("/music/Beat 1.2.wav");
    options.bitDepth = 32;
    ExportPanel panel (exporter, std::move (host), options, std::move (ranges));

    auto* format = findControl<Segmented> (panel, "Format");
    REQUIRE (format != nullptr);
    ui.click (*format, { format->getWidth() - 10, 10 });
    findControl<Button> (panel, "Export")->onClick();
    REQUIRE (started.size() == 1);
    CHECK_FALSE (started[0].range);                 // a selection is exported only when it is asked for

    auto* range = findControl<Dropdown> (panel, "Range");
    REQUIRE (range != nullptr);
    range->setSelected (3);
    range->onChange (3);
    findControl<Button> (panel, "Export")->onClick();
    REQUIRE (started.size() == 2);
    CHECK (started[0].file.getFileName() == "Beat 1.2.flac");
    CHECK (started[0].bitDepth == 24);              // FLAC has no 32 bits
    CHECK (started[1].range == std::pair<notation::Ticks, notation::Ticks> { 15360, 2 * 15360 });
    CHECK (started[0].files == ExportOptions::Files::mix);
}
