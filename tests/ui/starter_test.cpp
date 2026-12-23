#include "UiFixture.h"
#include "app/Starter.h"
#include "engine/Export.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

namespace
{
juce::AudioBuffer<float> render (const Project& project)
{
    const juce::TemporaryFile file (".wav");
    ExportOptions options;
    options.file = file.getFile();
    const auto job = Export::create (project, options);
    REQUIRE (job);
    REQUIRE ((*job)->renderNow());

    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.getFile().createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
}

constexpr int step = (int) (0.25 * 60.0 / 140.0 * 44100);        // a sixteenth note at 140 bpm
}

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

    const auto audio = render (ui.session.project());
    CHECK (audio.getMagnitude (0, 2 * step - 500) < 0.001f);
    CHECK (audio.getMagnitude (2 * step, 4000) > 0.1f);
}

TEST_CASE ("the rows of a new project are balanced", "[ui][starter]")
{
    UiFixture ui;
    app::addStarterTracks (ui.session);

    const auto peakOf = [&] (const std::string& row)
    {
        REQUIRE (ui.session.run ("notes.set(pat1, '" + row + ": 1')", {}));
        const auto audio = render (ui.session.project());
        REQUIRE (ui.session.undo());
        return juce::Decibels::gainToDecibels (audio.getMagnitude (0, audio.getNumSamples()));
    };

    const float kick = peakOf ("Kick"), bass = peakOf ("808"), clap = peakOf ("Clap"), closed = peakOf ("Hat closed"), open = peakOf ("Hat open");
    INFO ("kick " << kick << ", 808 " << bass << ", clap " << clap << ", closed " << closed << ", open " << open);

    CHECK (std::abs (kick - bass) < 3.0f);              // the two that carry the beat
    CHECK (clap < kick);
    CHECK (clap > kick - 5.0f);
    CHECK (std::abs (closed - open) < 2.0f);
    CHECK (closed < kick - 5.0f);                       // hats play the most, so they sit behind
    CHECK (closed > kick - 14.0f);

    // Together they leave room for a melody without touching full scale.
    REQUIRE (ui.session.run ("notes.set(pat1, 'Kick: 1 2.75 3.5; Clap: 3; Hat closed: 1..4.75/.5; Hat open: 4.5; 808: 1:2 3.5:1')", {}));
    const auto beat = render (ui.session.project());
    const auto peak = beat.getMagnitude (0, beat.getNumSamples());
    CHECK (peak > 0.5f);
    CHECK (peak < 0.9f);
}
