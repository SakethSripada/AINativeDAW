#include "EngineFixture.h"
#include "model/Patterns.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;
using notation::Note;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

struct Fixture : test::EngineFixture
{
    std::unique_ptr<Project> project = newProject();

    te::Track& addTrack (const char* name)
    {
        auto track = project->edit().insertNewAudioTrack (te::TrackInsertPoint::getEndOfTracks (project->edit()), nullptr);
        track->setName (name);
        project->assignRef (track->state, Kind::track);
        return *track;
    }
};
}

TEST_CASE_METHOD (Fixture, "a clip loops its pattern at the right times", "[patterns]")
{
    auto& track = addTrack ("Drums");
    auto pattern = patterns::create (*project, track, "Beat", 4 * beat);
    patterns::setNotes (*project, pattern, 1, { { 0, 36 }, { beat * 5 / 2, 38 } });

    SECTION ("from the start")
    {
        patterns::place (*project, pattern, 4 * beat, 8 * beat);
        const auto events = render (*project);
        REQUIRE (events.size() == 4);
        const std::vector<std::pair<int, double>> expected { { 36, 2.0 }, { 38, 3.25 }, { 36, 4.0 }, { 38, 5.25 } };

        for (size_t i = 0; i < expected.size(); ++i)
        {
            CHECK (events[i].pitch == expected[i].first);
            CHECK (events[i].seconds == Approx (expected[i].second).margin (0.001));
        }
    }

    SECTION ("from an offset")
    {
        patterns::place (*project, pattern, 4 * beat, 4 * beat, 2 * beat);
        const auto events = render (*project);
        REQUIRE (events.size() == 2);
        CHECK (events[0].pitch == 38);
        CHECK (events[0].seconds == Approx (2.25).margin (0.001));
        CHECK (events[1].seconds == Approx (3.0).margin (0.001));
    }
}

TEST_CASE_METHOD (Fixture, "notes with a chance play as often as they say", "[patterns]")
{
    auto& track = addTrack ("Hat");
    auto pattern = patterns::create (*project, track, "Hat", 64 * beat);
    std::vector<Note> notes;

    for (int i = 0; i < 256; ++i)
    {
        Note n { i * beat / 4, 42 };
        n.chance = 25;
        notes.push_back (n);
    }

    patterns::setNotes (*project, pattern, 1, notes);
    patterns::place (*project, pattern, 0, 64 * beat);
    const auto count = render (*project).size();
    CHECK (count > 40);
    CHECK (count < 90);
    CHECK (render (*project).size() == count);
}

TEST_CASE_METHOD (Fixture, "projects survive saving and loading", "[patterns]")
{
    auto& track = addTrack ("Drums");
    auto pattern = patterns::create (*project, track, "Beat", 4 * beat);
    Note note { beat, 36 };
    note.slide = true;
    note.pan = -30;
    patterns::setNotes (*project, pattern, 1, { { 0, 36 }, note });
    const auto clip = patterns::place (*project, pattern, 0, 8 * beat);
    project->edit().flushState();

    const auto opened = openProject (*engine, juce::ValueTree::fromXml (project->edit().state.toXmlString()));
    REQUIRE (opened != nullptr);
    auto& loaded = *opened;
    CHECK (loaded.nameOf ({ Kind::track, 1 }) == "Drums");
    CHECK (patterns::notesIn (loaded, patterns::find (loaded, 1)) == patterns::notesIn (*project, pattern));
    REQUIRE (loaded.exists (*clip));
    CHECK (render (loaded).size() == 4);

    juce::ValueTree another ("TEST");
    CHECK (loaded.assignRef (another, Kind::track).number == 2);
}
