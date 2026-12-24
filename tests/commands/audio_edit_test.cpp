#include "commands/SessionFixture.h"
#include "dsp/DrumLoop.h"
#include "model/Clips.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

/** Clicks on every half second of a file of four seconds, which is every beat at 120 bpm. */
struct Fixture : test::SessionFixture
{
    juce::TemporaryFile file { ".wav" };

    Fixture()
    {
        std::vector<float> audio (4 * 44100);
        for (std::size_t start = 0; start < audio.size(); start += 22050)
            for (std::size_t i = 0; i < 2000; ++i) audio[start + i] = 0.5f * std::exp (-(float) i / 300.0f) * std::sin ((float) i * 0.3f);
        for (std::size_t i = 3 * 44100; i < 3 * 44100 + 2000; ++i) audio[i] *= 0.5f;
        test::writeAudio (file.getFile(), audio);
        run ("song.tempo = 120; t = track.add('Loop'); c = audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=2, tempo=120); c.loop = off");
    }

    te::WaveAudioClip& clip (int n = 1)     { return *clips::find (session.project(), n).audio; }

    /** Where in the song a second of the file is, in beats from the start of the clip. */
    double beatOf (double seconds)
    {
        const auto timing = audioclips::timingOf (clip());
        return timing.ticksAt (seconds) / beat - 4.0;
    }
};
}

TEST_CASE_METHOD (Fixture, "a pin moves one beat of a clip and leaves the ends where they are", "[audio]")
{
    const auto length = clips::find (session.project(), 1).length;
    run ("audio.pin(c1, at=1.01s, beat=3.5)");              // the click is at 1 s, beat 3
    CHECK (beatOf (1.0) == Approx (2.5).margin (0.001));
    CHECK (beatOf (0.5) == Approx (1.25).margin (0.001));
    CHECK (beatOf (4.0) == Approx (8.0).margin (0.001));
    CHECK (clips::find (session.project(), 1).length == length);

    // The next one only moves what lies between its neighbors.
    run ("audio.pin(c1, at=2s, beat=5)");
    CHECK (beatOf (1.0) == Approx (2.5).margin (0.001));
    CHECK (beatOf (2.0) == Approx (4.0).margin (0.001));
    run ("audio.pin(c1, at=2s, beat=4.75)");
    CHECK (beatOf (2.0) == Approx (3.75).margin (0.001));
    CHECK (beatOf (1.0) == Approx (2.5).margin (0.001));

    run ("audio.unpin(c1, at=1s)");
    CHECK (beatOf (1.0) == Approx (3.75 / 2).margin (0.001));
    run ("audio.unpin(c1)");
    CHECK (valueOf ("c1.warp") == "\"\"");

    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (beatOf (1.0) == Approx (2.5).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "pins that can't be are refused", "[audio]")
{
    run ("audio.pin(c1, at=1s, beat=3)");
    CHECK (contains (errorFrom ("audio.pin(c1, at=2s, beat=2)"), "tempo"));
    CHECK (contains (errorFrom ("audio.pin(c1, at=9s)"), "only 4s long"));
    CHECK (contains (errorFrom ("audio.unpin(c1, at=1.5s)"), "no pin at 1.5s"));
    run ("c1.reverse = on");
    CHECK (contains (errorFrom ("audio.pin(c1, at=1s)"), "reversed"));
}

TEST_CASE_METHOD (Fixture, "a place that is meant exactly doesn't move to an attack", "[audio]")
{
    run ("audio.pin(c1, at=1.02s, beat=3.5, exact=on)");
    CHECK (beatOf (1.02) == Approx (2.5).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "the beats of a clip are counted twice or half as fast", "[audio]")
{
    run ("audio.recount(c1, by=half)");
    CHECK (valueOf ("c1.tempo") == "60bpm");
    CHECK (beatOf (2.0) == Approx (2.0).margin (0.001));
    run ("audio.pin(c1, at=1s, beat=2.25)");
    run ("audio.recount(c1, by=double)");
    CHECK (beatOf (1.0) == Approx (2.5).margin (0.001));
    CHECK (contains (errorFrom ("audio.recount(c1, by=third)"), "double or half"));
}

TEST_CASE_METHOD (Fixture, "a clip is normalized to the loudest of what it plays", "[audio]")
{
    run ("audio.normalize(c1, to=-6dB)");
    const double whole = clip().getGainDB();
    CHECK (juce::Decibels::gainToDecibels (renderAudio (session.project()).getMagnitude (0, 6 * 44100)) == Approx (-6.0).margin (0.1));

    // The last part of the file is 6 dB lower.
    run ("clip.trim(c1, start=3.3); audio.normalize(c1, to=-6dB)");
    CHECK (clip().getGainDB() == Approx (whole).margin (0.1));
    run ("clip.trim(c1, end=3.4); audio.normalize(c1, to=-6dB)");
    CHECK (clip().getGainDB() == Approx (whole + 6.0).margin (0.1));
    REQUIRE (session.undo());
    CHECK (clip().getGainDB() == Approx (whole).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "fades have curves", "[audio]")
{
    juce::TemporaryFile level (".wav");
    test::writeConstant (level.getFile(), 0.5f, 4 * 44100);
    run ("s = track.add('Tone'); d = audio.add(s, '" + level.getFile().getFullPathName().toStdString() + "', at=1); d.follow = off; c1.mute = on; d.fadeIn = 1000ms; d.fadeOut = 1000ms");
    const auto levelAt = [&] (double seconds) { return (double) renderAudio (session.project()).getSample (0, (int) (seconds * 44100)) / 0.5; };
    CHECK (levelAt (0.25) == Approx (0.25).margin (0.01));
    run ("c2.fadeInCurve = round; c2.fadeOutCurve = hollow");
    CHECK (levelAt (0.25) > 0.35);
    CHECK (levelAt (3.75) < 0.15);
    run ("c2.fadeInCurve = smooth");
    CHECK (levelAt (0.25) < 0.2);
    CHECK (levelAt (0.75) > 0.8);
    CHECK (contains (get ("c2"), "fadeInCurve=smooth"));
}

TEST_CASE_METHOD (Fixture, "the whole file has a place in the song, also what isn't played", "[audio]")
{
    run ("clip.trim(c1, start=2.3); audio.pin(c1, at=2s, beat=5.5)");
    const auto lines = audioclips::timingOf (clip()).wholeFile();
    CHECK (lines.front().seconds == Approx (0).margin (1e-6));
    CHECK (lines.front().at < 6 * beat);
    CHECK (lines.back().at + (4.0 - lines.back().seconds) / lines.back().perTick == Approx (12 * beat));
}
