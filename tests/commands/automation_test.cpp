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
