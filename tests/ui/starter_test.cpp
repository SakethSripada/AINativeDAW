#include "UiFixture.h"
#include "app/Starter.h"
#include "engine/Export.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

TEST_CASE ("the first click on a new project makes a sound", "[ui][starter]")
{
    UiFixture ui;
    app::addStarterTracks (ui.session);
    ui.view->setSize (1600, 1000);
    ui.view->editors().show (Editor::steps);
    auto& rows = dynamic_cast<StepsView&> (*ui.view->editors().currentPane()).rows();
    REQUIRE (ui.view->state().scene.pattern (1) != nullptr);

    // The third step of the kick, which is the first row.
    StepLayout layout { 960, 4 * 3840, 4 * 3840 };
    layout.fitTo (rows.getWidth() - StepsCanvas::headerWidth);
    ui.click (rows, { StepsCanvas::headerWidth + layout.xOf (2) + 8, 15 });
    REQUIRE (ui.view->state().scene.pattern (1)->notes.at (1).size() == 1);

    const juce::TemporaryFile file (".wav");
    ExportOptions options;
    options.file = file.getFile();
    const auto job = Export::create (ui.session.project(), options);
    REQUIRE (job);
    REQUIRE ((*job)->renderNow());

    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.getFile().createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);

    const int hit = (int) (0.5 * 60.0 / 140.0 * reader->sampleRate);        // half a beat at 140 bpm
    CHECK (audio.getMagnitude (0, hit - 500) < 0.001f);
    CHECK (audio.getMagnitude (hit, 4000) > 0.1f);
}
