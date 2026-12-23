#include "SessionFixture.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
/** A track that plays a steady level for four beats, and a track to send it to. */
struct SendFixture : test::SessionFixture
{
    juce::TemporaryFile file { ".wav" };

    SendFixture()
    {
        test::writeConstant (file.getFile(), 0.2f, 4 * 44100);
        run ("v = track.add('Vox'); s = device.add(v, 'sampler'); s.velocity = 0%; s.sample = '" + file.getFile().getFullPathName().toStdString() + "'\n"
             "clip.add(v, at=1, len=1bar, notes='1:4'); r = track.add('Room')");
    }

    /** 1 is the track on its own. */
    float level()       { return renderAudio (session.project()).getSample (0, 40000) / 0.2f; }
};
}

TEST_CASE_METHOD (SendFixture, "a send adds its share of the sound", "[routing]")
{
    CHECK (level() == Approx (1.0f).margin (0.01));

    run ("x = send.add(Vox, to=Room, level=-6dB)");
    CHECK (contains (get ("t1"), "sends d2 t2 -6dB"));
    CHECK (level() == Approx (1.5f).margin (0.01));

    run ("d2.level = 0dB");
    CHECK (level() == Approx (2.0f).margin (0.01));

    SECTION ("after the fader by default, before it on request")
    {
        run ("Vox.vol = -100dB");
        CHECK (std::abs (level()) < 0.001f);
        run ("d2.pre = on");
        CHECK (level() == Approx (1.0f).margin (0.01));
        REQUIRE (session.undo());
        CHECK (get ("d2.pre") == "d2.pre=off");
    }

    SECTION ("muting the sender or the receiver silences it")
    {
        run ("Vox.mute = on");
        CHECK (std::abs (level()) < 0.001f);
        run ("Vox.mute = off; Room.mute = on");
        CHECK (level() == Approx (1.0f).margin (0.01));
    }

    SECTION ("soloing the sender keeps the receiver audible")
    {
        run ("Vox.solo = on");
        CHECK (level() == Approx (2.0f).margin (0.01));
    }

    SECTION ("it can be switched off and sent elsewhere")
    {
        run ("d2.active = off");
        CHECK (level() == Approx (1.0f).margin (0.01));
        run ("d2.active = on; o = track.add('Other'); d2.to = o; o.mute = on");
        CHECK (get ("d2.to") == "d2.to=t3");
        CHECK (level() == Approx (1.0f).margin (0.01));
    }
}

TEST_CASE_METHOD (SendFixture, "effects on the receiver only change what was sent", "[routing]")
{
    SECTION ("added before the send")   { run ("u = device.add(Room, 'utility'); u.gain = -20dB; send.add(Vox, to=Room)"); }
    SECTION ("added after it")          { run ("send.add(Vox, to=Room); u = device.add(Room, 'utility'); u.gain = -20dB"); }

    SECTION ("moved there")
    {
        run ("send.add(Vox, to=Room); o = track.add('Other'); u = device.add(o, 'utility'); u.gain = -20dB; device.move(u, on=Room)");
    }

    CHECK (level() == Approx (1.1f).margin (0.01));
}

TEST_CASE_METHOD (SendFixture, "routing can't feed back", "[routing]")
{
    run ("a = send.add(Vox, to=Room); g = track.group('Bus', [Vox])");

    CHECK (contains (errorFrom ("send.add(Room, to=Vox)"), "feedback loop: t1 > t2 > t1"));
    CHECK (contains (errorFrom ("send.add(Room, to=Room)"), "feedback loop"));
    CHECK (contains (errorFrom ("track.move(Room, in=Bus); send.add(Bus, to=Room)"), "feedback loop"));
    CHECK (contains (errorFrom ("c = device.add(Vox, 'compressor'); c.sidechain = Room"), "feedback loop"));
    CHECK (contains (errorFrom ("send.add(Vox, to=Room)"), "already sends there with d2"));
    CHECK (contains (errorFrom ("device.move(d2, after=d1)"), "isn't in the chain"));
    run ("send.add(Vox, to=Bus)");              // twice on the bus, but no loop
}

TEST_CASE_METHOD (SendFixture, "sends follow their tracks", "[routing]")
{
    run ("send.add(Vox, to=Room, level=-6dB); g = track.group('Bus', [Vox, Room])");
    const auto before = state();

    run ("track.copy(Bus)");
    // The copied voice sends to the copied room, so each pair sounds like the first.
    CHECK (contains (get ("Bus copy"), "group"));
    CHECK (contains (get ("t5"), "sends d4 t6 -6dB"));
    CHECK (level() == Approx (3.0f).margin (0.02));
    REQUIRE (session.undo());
    CHECK (state() == before);

    run ("track.copy(Vox)");
    CHECK (contains (get ("Vox copy"), " t2 -6dB"));
    REQUIRE (session.undo());

    run ("track.delete(Room)");
    CHECK (! contains (get ("t1"), "sends"));
    REQUIRE (session.undo());
    CHECK (state() == before);
    CHECK (contains (get ("t1"), "sends d2 t2 -6dB"));
    CHECK (level() == Approx (1.5f).margin (0.01));
}
