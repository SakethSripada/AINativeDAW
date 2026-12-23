#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "engine/Transport.h"
#include "commands/Query.h"
#include "commands/Session.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace daw;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr notation::Ticks beat = notation::ticksPerBeat;

struct Player
{
    std::unique_ptr<te::Engine> engine = createEngine ("AINativeDAW-tests");
    commands::Session session { createProject (*engine) };
    Transport transport { session.project() };
};
}

TEST_CASE_METHOD (Player, "position, loop and metronome", "[engine][transport]")
{
    REQUIRE (session.run ("song.tempo = 120", {}));
    transport.setPosition (4 * beat);
    CHECK (std::abs (transport.position() - 4 * beat) <= 1);
    CHECK_THAT (transport.seconds(), WithinAbs (2.0, 1e-3));

    CHECK_FALSE (transport.isLooping());
    transport.setLoopRange ({ 4 * beat, 12 * beat });
    transport.setLooping (true);
    CHECK (transport.isLooping());
    CHECK (transport.loopRange() == Transport::Range { 4 * beat, 12 * beat });

    transport.setMetronome (true);
    CHECK (transport.isMetronomeOn());
    CHECK (session.stepsSince (0).empty());     // none of this is an edit
}

TEST_CASE_METHOD (Player, "a saved project opens the same", "[engine][file]")
{
    REQUIRE (session.run ("k = track.add('Kick'); d = device.add(k, 'utility'); d.gain = -4dB; clip.add(k, at=3, len=2bar, notes='1 2.75 3v80'); k.vol = -5; song.key = 'Fm'", {}));
    const juce::TemporaryFile file (projectFileExtension);
    REQUIRE (saveProject (session.project(), file.getFile()));
    auto opened = loadProject (*engine, file.getFile());
    REQUIRE (opened);
    const commands::Session again { std::move (*opened) };

    for (auto* query : { "song", "t1", "d1", "c1", "pat1" })
    {
        const auto before = commands::read (session, query), after = commands::read (again, query);
        CAPTURE (query);
        REQUIRE (before);
        REQUIRE (after);
        CHECK (before->substr (before->find ('\n')) == after->substr (after->find ('\n')));
    }
}

TEST_CASE_METHOD (Player, "a damaged file is refused", "[engine][file]")
{
    const juce::TemporaryFile file (projectFileExtension);
    file.getFile().replaceWithText ("not a project");
    CHECK_FALSE (loadProject (*engine, file.getFile()));
    CHECK_FALSE (loadProject (*engine, juce::File ("/nowhere/at/all.daw")));
}
