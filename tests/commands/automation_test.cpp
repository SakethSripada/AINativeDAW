#include "SessionFixture.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct AutomationFixture : test::SessionFixture
{
    juce::TemporaryFile file { ".wav" };

    /** A steady level for four bars. A bar takes two seconds. */
    void addSteadyTrack()
    {
        test::writeConstant (file.getFile(), 0.2f, 9 * 44100);
        run ("v = track.add('Vox'); s = device.add(v, 'sampler'); s.velocity = 0%; s.sample = '" + file.getFile().getFullPathName().toStdString() + "'\n"
             "p = pattern.add(v, len=4bar, notes='1:16'); clip.place(p, at=1)");
    }

    static float decibelsAt (const juce::AudioBuffer<float>& audio, double seconds)
    {
        return juce::Decibels::gainToDecibels (std::abs (audio.getSample (0, (int) (seconds * 44100))) / 0.2f, -120.0f);
    }
};
}

TEST_CASE_METHOD (AutomationFixture, "a curve is heard, read back and undone", "[automation]")
{
    addSteadyTrack();
    run ("u = device.add(Vox, 'utility')");
    const auto before = state();
    run ("automation.set(d2.gain, '1=0dB 3=-20dB 3.3=-6dB_ 4=0dB')");

    CHECK (get ("d2.gain.automation") == "d2.gain.automation 1=0dB 3=-20dB 3.3=-6dB_ 4=0dB");
    CHECK (get ("t1.automation") == "d2.gain 1=0dB 3=-20dB 3.3=-6dB_ 4=0dB");
    CHECK (contains (get ("d2"), "automated=gain"));

    const auto audio = renderAudio (session.project());
    CHECK (decibelsAt (audio, 2.0) == Approx (-10).margin (0.3));
    CHECK (decibelsAt (audio, 3.9) == Approx (-19.5).margin (0.3));
    CHECK (decibelsAt (audio, 5.5) == Approx (-6).margin (0.3));
    CHECK (decibelsAt (audio, 6.5) == Approx (0).margin (0.3));

    REQUIRE (session.undo());
    CHECK (state() == before);
    CHECK (get ("d2.automation") == "d2 has no automation");
    CHECK (decibelsAt (renderAudio (session.project()), 3.9) == Approx (0).margin (0.1));
}

TEST_CASE_METHOD (AutomationFixture, "faders, sends and switches can be automated", "[automation]")
{
    addSteadyTrack();
    run ("r = track.add('Room'); x = send.add(Vox, to=r); u = device.add(r, 'eq'); u.output = -24dB\n"
         "automation.set(Vox.vol, '1=-12dB_ 2=0dB'); automation.set(Vox.pan, '1=0 4=50'); automation.set(x.level, '1=-6dB'); automation.set(u.active, '1=on 3=off')");

    CHECK (get ("Vox.vol.automation") == "t1.vol.automation 1=-12dB_ 2=0dB");
    CHECK (get ("Vox.pan.automation") == "t1.pan.automation 1=0 4=50");
    CHECK (get ("d3.active.automation") == "d3.active.automation 1=on 3=off");
    CHECK (contains (get ("t1"), "automated=vol,pan"));
    CHECK (get ("d2.level.automation") == "d2.level.automation 1=-6dB");

    run ("automation.clear(Vox.pan)");
    const auto audio = renderAudio (session.project());
    CHECK (decibelsAt (audio, 1.0) == Approx (-12).margin (0.5));
    CHECK (decibelsAt (audio, 3.0) == Approx (0).margin (0.3));
    CHECK (decibelsAt (audio, 5.0) == Approx (juce::Decibels::gainToDecibels (1.501)).margin (0.3));     // the room opens
}

TEST_CASE_METHOD (AutomationFixture, "frequencies sweep evenly in pitch", "[automation]")
{
    run ("k = track.add('Kick'); f = device.add(k, 'filter'); automation.set(f.cutoff, '1=100Hz 3=10kHz')");
    const auto parameter = session.project().device (1)->getAutomatableParameterByID ("cutoff");
    parameter->updateToFollowCurve (te::TimePosition::fromSeconds (2.0));
    CHECK (parameter->getCurrentValue() == Approx (1000).epsilon (0.01));
}

TEST_CASE_METHOD (AutomationFixture, "part of a curve can be replaced", "[automation]")
{
    run ("k = track.add('Kick'); automation.set(k.vol, '1=-10dB 2=-20dB 3=-30dB 4=-40dB')");
    run ("automation.set(Kick.vol, '2.3=0dB', bars=2..3)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=-10dB 2.3=0dB 3=-30dB 4=-40dB");
    run ("automation.set(Kick.vol, '2=-1dB 3=-2dB', bars=2..3)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=-10dB 2=-1dB 3=-2dB 4=-40dB");
    run ("automation.clear(Kick.vol, bars=1..3)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 3=-2dB 4=-40dB");
}

TEST_CASE_METHOD (AutomationFixture, "curves stay on their bars when the tempo changes", "[automation]")
{
    run ("k = track.add('Kick'); automation.set(k.vol, '1=-10dB 5.2+1/3=-20dB')");
    run ("song.tempo = 87.3");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=-10dB 5.2+1/3=-20dB");
    REQUIRE (session.undo());
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=-10dB 5.2+1/3=-20dB");
}

TEST_CASE_METHOD (AutomationFixture, "automation explains its mistakes", "[automation]")
{
    run ("k = track.add('Kick'); f = device.add(k, 'filter')");
    CHECK (contains (errorFrom ("automation.set(d1.cutoff, '1=5dB')"), "at 1: "));
    CHECK (contains (errorFrom ("automation.set(d1.cutoff, '1=90kHz')"), "outside"));
    CHECK (contains (errorFrom ("automation.set(d1.cutof, '1=1kHz')"), "Did you mean cutoff"));
    CHECK (contains (errorFrom ("automation.set(Kick.name, '1=x')"), "can't be automated"));
    CHECK (contains (errorFrom ("automation.set(Kick, '1=x')"), "such as d2.freq"));
    CHECK (contains (errorFrom ("automation.set(Kick.vol, '7=0dB', bars=2..3)"), "outside the bars"));

    run ("automation.set(Kick.vol, '1=0dB')");
    const auto outcome = run ("Kick.vol = -3dB");
    REQUIRE (outcome.notices.size() == 1);
    CHECK (contains (outcome.notices[0], "is automated"));
}

TEST_CASE_METHOD (AutomationFixture, "automation goes along with a clip that is moved or copied", "[automation][clips]")
{
    addSteadyTrack();
    run ("automation.set(Vox.vol, '1=0dB_ 2=-20dB_ 3=-6dB_ 5=-12dB'); u = device.add(Vox, 'utility'); automation.set(u.gain, '1=0dB 5=-20dB 9=0dB'); clip.trim(c1, end=3)");
    const auto before = state();

    run ("clip.move(c1, to=9)");                        // unless it is told to, it stays
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=0dB_ 2=-20dB_ 3=-6dB_ 5=-12dB");
    REQUIRE (session.undo());

    run ("clip.move(c1, to=9, automation=on)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=0dB_ 3=-6dB_ 5=-12dB 9=-12dB_ 9=0dB_ 10=-20dB_ 11=-12dB");
    CHECK (get ("d2.gain.automation") == "d2.gain.automation 1=0dB_ 3=-10dB 5=-20dB 9=0dB 11=-10dB_ 11=0dB");
    REQUIRE (session.undo());
    CHECK (state() == before);

    run ("clip.copy(c1, to=9, times=2, automation=on)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=0dB_ 2=-20dB_ 3=-6dB_ 5=-12dB 9=-12dB_ 9=0dB_ 10=-20dB_ 11=0dB_ 12=-20dB_ 13=-12dB");
    REQUIRE (session.undo());

    run ("b = track.add('Bass'); automation.set(b.vol, '1=-3dB 5=-9dB')");      // other tracks are left alone
    run ("clip.move(c1, to=9, automation=on)");
    CHECK (get ("Bass.vol.automation") == "t2.vol.automation 1=-3dB 5=-9dB");
}

TEST_CASE_METHOD (AutomationFixture, "automation is copied to other bars and other values", "[automation]")
{
    run ("a = track.add('A'); b = track.add('B'); automation.set(a.vol, '1=-60dB 3=-6dB 9=0dB'); automation.set(b.pan, '1=-50 3=50')");
    run ("automation.copy(t1.vol, bars=1..3, to=9)");
    CHECK (get ("t1.vol.automation") == "t1.vol.automation 1=-60dB 3=-6dB 9=0dB_ 9=-60dB 11=-6dB_ 11=0dB");

    run ("automation.copy(t1.vol, bars=9..11, on=t2.vol)");
    CHECK (get ("t2.vol.automation") == "t2.vol.automation 9=0dB_ 9=-60dB 11=-6dB_ 11=0dB");

    // Between values of a different kind it goes as far up.
    run ("f = device.add(b, 'filter'); automation.copy(t2.pan, bars=1..3, on=f.cutoff)");
    CHECK (contains (get ("d1.cutoff.automation"), "1="));

    CHECK (contains (errorFrom ("automation.copy(t1.pan, bars=1..3, to=5)"), "t1.pan has no automation"));
    CHECK (contains (errorFrom ("automation.copy(t1.vol, bars=1..3)"), "needs to or on"));
}

TEST_CASE_METHOD (AutomationFixture, "a curve comes back when even the making of its track is undone and redone", "[automation]")
{
    const auto first = session.undoableSteps().size();
    for (auto* step : { "a = track.add('Pad'); device.add(a, 'utility')", "automation.set(t1.vol, '1=-20dB')", "automation.set(t1.vol, '1=-20dB 9=0dB')", "automation.set(d1.gain, '1=-20dB 9=0dB')" })
    {
        run (step);
        runMessages();
    }

    const auto level = get ("t1.vol.automation"), gain = get ("d1.gain.automation");

    while (session.undoableSteps().size() > first) REQUIRE (session.undo());
    runMessages (2500);     // by then the engine has let go of what the track had
    while (session.canRedo())
    {
        REQUIRE (session.redo());
        runMessages();
    }

    CHECK (contains (level, "9=0dB"));
    CHECK (get ("t1.vol.automation") == level);
    CHECK (get ("d1.gain.automation") == gain);
}
