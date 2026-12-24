#include "SessionFixture.h"
#include "commands/Silence.h"

using namespace daw;
using commands::Silence;
using Cause = Silence::Cause;

namespace
{
struct Silent : test::SessionFixture
{
    Silent()
    {
        run ("g = track.group('Beat'); k = track.add('Kick', in=g); device.add(k, 'wavetable'); h = track.add('Hat', in=g); device.add(h, 'wavetable')\n"
             "b = track.add('Bass'); device.add(b, 'wavetable')\n"
             "p = pattern.add(g, len=1bar, notes='Kick: 1 3'); clip.place(p, at=1)\n"
             "clip.add(b, at=1, len=1bar, notes='C2@1')");
    }

    Silence of (const std::string& name)
    {
        const auto silent = commands::silentTracks (session.project());
        const auto found = silent.find (session.project().find (name, { Kind::track })->number);
        return found != silent.end() ? found->second : Silence();
    }

    int number (const std::string& name)        { return session.project().find (name, { Kind::track })->number; }
};
}

TEST_CASE_METHOD (Silent, "a track says why it is silent, the most basic cause first", "[silence]")
{
    CHECK (of ("Bass") == Silence());
    CHECK (of ("Kick") == Silence());

    run ("Bass.vol = -100dB");
    CHECK (of ("Bass").cause == Cause::levelDown);

    // What moves the fader can bring it up again.
    run ("m = mod.add(Bass, lfo); mod.route(m, Bass.vol, 50%)");
    CHECK (of ("Bass") == Silence());
    run ("mod.clear(m1)");
    CHECK (of ("Bass").cause == Cause::levelDown);
    run ("Kick.solo = on");
    CHECK (of ("Bass") == Silence { Cause::otherSoloed, number ("Kick") });
    run ("Bass.mute = on");
    CHECK (of ("Bass") == Silence { Cause::muted, 0 });
    run ("device.delete(d3)");
    CHECK (of ("Bass").cause == Cause::noInstrument);
    CHECK (contains (get ("Bass"), "silent: no instrument"));
}

TEST_CASE_METHOD (Silent, "a muted group silences what is in it", "[silence]")
{
    run ("Beat.mute = on");
    CHECK (of ("Kick") == Silence { Cause::muted, number ("Beat") });
    CHECK (contains (get ("Kick"), "silent: Beat is muted"));
}

TEST_CASE_METHOD (Silent, "nothing to play is new and not broken", "[silence]")
{
    // The hat has a lane in the group's clip, but no notes yet. Groups only pass sound on.
    run ("Hat.mute = on; track.add('New')");
    CHECK (of ("Hat") == Silence());
    CHECK (of ("New") == Silence());
    CHECK (of ("Beat") == Silence());
}
