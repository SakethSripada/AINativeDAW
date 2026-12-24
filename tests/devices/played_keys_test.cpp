#include "devices/PlayedKeys.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using daw::devices::PlayedKeys;
using daw::dsp::NoteEvent;

namespace
{
NoteEvent on (int id, float pitch, float velocity = 1.0f)       { return { .type = NoteEvent::Type::on, .noteId = id, .pitch = pitch, .velocity = velocity }; }
void take (PlayedKeys& keys, NoteEvent e)                       { keys.take ({ &e, 1 }); }
}

TEST_CASE ("displays see which keys are held and how often each was struck", "[devices]")
{
    PlayedKeys keys;
    CHECK (keys.at (60).strikes == 0);
    take (keys, on (1, 60.2f, 0.5f));
    CHECK (keys.at (60).isHeld);
    CHECK (keys.at (60).strikes == 1);
    CHECK (keys.at (60).velocity == Catch::Approx (0.5).margin (0.01));

    take (keys, on (2, 60));
    take (keys, NoteEvent::end (0, 1));
    CHECK (keys.at (60).isHeld);                                // by the second
    CHECK (keys.at (60).strikes == 2);
    take (keys, NoteEvent::end (0, 2));
    CHECK_FALSE (keys.at (60).isHeld);
    CHECK (keys.at (60).strikes == 2);
}

TEST_CASE ("a slide takes the held key with it", "[devices]")
{
    PlayedKeys keys;
    take (keys, on (1, 60));
    take (keys, { .type = NoteEvent::Type::slide, .noteId = 1, .pitch = 64 });
    CHECK_FALSE (keys.at (60).isHeld);
    CHECK (keys.at (64).isHeld);
    CHECK (keys.at (64).strikes == 0);                          // nobody struck it
    take (keys, { .type = NoteEvent::Type::allOff });
    CHECK_FALSE (keys.at (64).isHeld);
}

TEST_CASE ("more notes than there is room for never stay held", "[devices]")
{
    PlayedKeys keys;
    for (int i = 0; i < 200; ++i) take (keys, on (i + 1, (float) (i % 100)));
    for (int i = 0; i < 200; ++i) take (keys, NoteEvent::end (0, i + 1));
    for (int k = 0; k < PlayedKeys::numKeys; ++k) CHECK_FALSE (keys.at (k).isHeld);
}
