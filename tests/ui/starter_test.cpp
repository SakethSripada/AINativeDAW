#include "Render.h"
#include "UiFixture.h"
#include "app/Starter.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::render;
using daw::test::UiFixture;

namespace
{
constexpr int step = (int) (0.25 * 60.0 / 140.0 * 44100);        // a sixteenth note at 140 bpm
}

TEST_CASE ("the first click on a new project makes a sound", "[ui][starter]")
{
    UiFixture ui;
    app::addStarterTracks (ui.session);
    ui.view->setSize (1600, 1000);
    ui.view->views().open (View::steps);
    auto& rows = dynamic_cast<StepsView&> (*ui.view->views().pane (View::steps)).rows();
    REQUIRE (ui.view->state().scene.pattern (1) == nullptr);

    // The third step of the kick, which is the first row.
    StepLayout layout { 960, 4 * 3840, 4 * 3840 };
    layout.fitTo (rows.getWidth() - StepsCanvas::headerWidth);
    ui.click (rows, { StepsCanvas::headerWidth + layout.xOf (2) + 8, 15 });
    REQUIRE (ui.view->state().scene.pattern (1) != nullptr);
    REQUIRE (ui.view->state().scene.pattern (1)->notes.at (1).size() == 1);

    // A beat that lasts, of which one writes a bar.
    REQUIRE (ui.view->state().scene.clipList().size() == 1);
    CHECK (ui.view->state().scene.clipList().front().end() == 8 * 4 * 3840);
    CHECK (ui.view->state().scene.pattern (1)->length == 4 * 3840);

    const auto audio = render (ui.session.project());
    CHECK (audio.getMagnitude (0, 2 * step - 500) < 0.001f);
    CHECK (audio.getMagnitude (2 * step, 4000) > 0.1f);
}

TEST_CASE ("a new project can't get louder than the output can play", "[ui][starter]")
{
    UiFixture ui;
    app::addStarterTracks (ui.session);
    REQUIRE (ui.session.run ("clip.add('Drums', at=1, len=1bar)", {}));
    REQUIRE (ui.session.run ("notes.set(pat1, 'Kick: 1 2 3 4; Clap: 1 2 3 4; Open hat: 1 2 3 4')", {}));
    REQUIRE (ui.session.run ("Drums.vol = 6dB", {}));
    const auto audio = render (ui.session.project());
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.7f);
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) < 1.0f);
}

TEST_CASE ("a song that is too loud for the output offers a limiter", "[ui][starter]")
{
    UiFixture ui;
    const auto notice = [&]
    {
        for (auto* child : ui.view->getChildren())
            if (auto* bar = dynamic_cast<NoticeBar*> (child); bar != nullptr && bar->isVisible()) return bar;
        return static_cast<NoticeBar*> (nullptr);
    };
    const auto play = [&] (float decibels) { ui.view->state().levels.hear (masterChannel, { decibels, decibels }, 0.02); ui.frame (0.3); };

    play (-1.0f);
    CHECK (notice() == nullptr);
    play (3.0f);
    REQUIRE (notice() != nullptr);
    CHECK (notice()->getTitle().contains ("clipping"));

    REQUIRE (ui.session.run ("device.add(master, 'limiter')", {}));
    ui.frame (0.3);
    CHECK (notice() == nullptr);
}

TEST_CASE ("the rows of a new project are balanced", "[ui][starter]")
{
    UiFixture ui;
    app::addStarterTracks (ui.session);
    REQUIRE (ui.session.run ("clip.add('Drums', at=1, len=1bar)", {}));

    const auto peakOf = [&] (const std::string& row)
    {
        REQUIRE (ui.session.run ("notes.set(pat1, '" + row + ": 1')", {}));
        const auto audio = render (ui.session.project());
        REQUIRE (ui.session.undo());
        return juce::Decibels::gainToDecibels (audio.getMagnitude (0, audio.getNumSamples()));
    };

    const float kick = peakOf ("Kick"), clap = peakOf ("Clap"), closed = peakOf ("Closed hat"), open = peakOf ("Open hat"), rim = peakOf ("Rim");
    INFO ("kick " << kick << ", clap " << clap << ", closed " << closed << ", open " << open << ", rim " << rim);

    CHECK (clap < kick);
    CHECK (clap > kick - 5.0f);
    CHECK (std::abs (closed - open) < 2.0f);
    CHECK (closed < kick - 5.0f);                       // hats play the most, so they sit behind
    CHECK (closed > kick - 14.0f);
    CHECK (rim < clap + 1.0f);
    CHECK (rim > closed - 3.0f);

    // Together they leave room for a bass and a melody without touching full scale.
    REQUIRE (ui.session.run ("notes.set(pat1, 'Kick: 1 2.75 3.5; Clap: 3; Closed hat: 1..4.75/.5; Open hat: 4.5')", {}));
    const auto beat = render (ui.session.project());
    const auto peak = beat.getMagnitude (0, beat.getNumSamples());
    CHECK (peak > 0.3f);
    CHECK (peak < 0.6f);
}
