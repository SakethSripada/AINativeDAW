#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

TEST_CASE ("an input's level rises at once, falls slowly and says what it means", "[ui][record]")
{
    InputLevel level;
    CHECK (level.word().isEmpty());
    CHECK (level.rise (0.1f));
    CHECK (level.word() == "Signal");
    CHECK_FALSE (level.rise (0.05f));
    CHECK (level.rise (1.0f));
    CHECK (level.word() == "Too loud");
    CHECK (level.fall (0.5f));
    CHECK (level.isHeard());
    CHECK (level.fall (1.0f));
    CHECK_FALSE (level.isHeard());
}

TEST_CASE ("the microphone of a computer hears its speakers, but not headphones or another one's", "[ui][record]")
{
    CHECK (RecordPanel::hearsSpeakers ("MacBook Pro Microphone", "MacBook Pro Speakers"));
    CHECK (RecordPanel::hearsSpeakers ("Built-in Microphone", "Built-in Output"));
    CHECK_FALSE (RecordPanel::hearsSpeakers ("Studio USB", "MacBook Pro Speakers"));
    CHECK_FALSE (RecordPanel::hearsSpeakers ("MacBook Pro Microphone", "External Headphones"));
    CHECK_FALSE (RecordPanel::hearsSpeakers ({}, "MacBook Pro Speakers"));
}

TEST_CASE ("a track without an instrument asks for a sound until an input is chosen for it", "[ui][record]")
{
    UiFixture ui ("track.add('Voice')");
    REQUIRE (ui.problem.empty());
    auto& w = ui.view->state();
    w.selectTrack (1);
    CHECK (RecordPanel::trackIn (w) == 0);
    w.recording.setSource (1, "a microphone");
    CHECK (RecordPanel::trackIn (w) == 1);
}
