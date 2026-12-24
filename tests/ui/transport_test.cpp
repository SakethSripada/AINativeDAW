#include "engine/EngineHost.h"
#include "engine/Transport.h"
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

    CHECK (transport.loopMode() == LoopMode::song);
    transport.setLoopRange ({ 4 * beat, 12 * beat });
    transport.setLooping (true);
    CHECK (transport.isLooping());
    CHECK (transport.loopRange() == Transport::Range { 4 * beat, 12 * beat });

    transport.setMetronome (true);
    CHECK (transport.isMetronomeOn());
    CHECK (session.stepsSince (0).empty());     // none of this is an edit
}
