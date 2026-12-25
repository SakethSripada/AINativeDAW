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
    ui.click (*format, { format->getWidth() * 5 / 8, 10 });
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

    auto* rate = findControl<Dropdown> (panel, "Sample rate");
    rate->setSelected (88200);
    rate->onChange (88200);
    ui.click (*format, { format->getWidth() - 10, 10 });
    CHECK_FALSE (findControl<Dropdown> (panel, "Bit depth")->isVisible());
    CHECK (findControl<Dropdown> (panel, "Bit rate")->isVisible());
    findControl<Button> (panel, "Export")->onClick();
    REQUIRE (started.size() == 3);
    CHECK (started[2].file.getFileName() == "Beat 1.2.mp3");
    CHECK (started[2].sampleRate == 44100);         // MP3 ends at 48 kHz
    CHECK (started[2].bitRate == 320);
}

TEST_CASE ("a mix that clips is told, with a way to export it below", "[ui][export]")
{
    test::UiFixture ui { "k = track.add('Kick'); device.add(k, 'drum', preset='Clean Kick'); clip.add(k, at=1, len=1bar, notes='1 3')\nu = device.add(master, 'utility'); u.gain = 20dB" };
    REQUIRE (ui.problem.empty());
    const auto folder = juce::File::createTempFile ("export");
    Exporter exporter;
    ExportPanel::Host host;
    std::vector<ExportOptions> started;
    host.start = [&] (const ExportOptions& o) { started.push_back (o); return exporter.start (ui.session.project(), o); };
    ExportOptions options;
    options.file = folder.getChildFile ("Loud.wav");
    ExportPanel panel (exporter, std::move (host), options, ExportPanel::rangesIn (ui.view->state(), {}));
    auto* again = findControl<Button> (panel, "Export again below -1 dB");
    REQUIRE (again != nullptr);
    CHECK_FALSE (again->isVisible());

    const auto waitFor = [&] (std::function<bool()> isDone)
    {
        struct Until final : juce::Timer
        {
            std::function<bool()> isDone;
            void timerCallback() override { if (isDone()) juce::MessageManager::getInstance()->stopDispatchLoop(); }
        } until;
        until.isDone = [isDone, start = juce::Time::getMillisecondCounter()] { return isDone() || juce::Time::getMillisecondCounter() - start > 20000; };
        until.startTimer (20);
        juce::MessageManager::getInstance()->runDispatchLoop();
        REQUIRE (isDone());
    };

    findControl<Button> (panel, "Export")->onClick();
    auto* show = findControl<Button> (panel, "Show in folder");
    waitFor ([&] { return show->isVisible(); });
    CHECK (panel.result().contains ("Exported Loud.wav, 0:0"));
    CHECK (panel.result().contains (folder.getFullPathName()));
    CHECK (panel.result().contains ("dB over in 2 places"));
    REQUIRE (again->isVisible());
    for (auto* b : { show, again }) CHECK (b->getRight() < findControl<Button> (panel, "Close")->getX());

    // What that writes is tested with the exports themselves.
    again->onClick();
    REQUIRE (started.size() == 2);
    CHECK (started[1].level == ExportOptions::Level::headroom);
    CHECK (started[1].file == options.file);
    CHECK_FALSE (again->isVisible());
    exporter.stop();
    folder.deleteRecursively();
}
