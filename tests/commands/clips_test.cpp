#include "SessionFixture.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "model/Clips.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
/** Audio files whose content tells where in the file a sound comes from. */
struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("clips");

    Fixture()               { folder.createDirectory(); }
    ~Fixture()              { folder.deleteRecursively(); }

    /** Two seconds that go up from 0 to 0.8, so the level is the time in the file times 0.4. */
    std::string ramp (const std::string& name = "ramp.wav")
    {
        return write (name, 2.0, [] (double t) { return 0.4 * t; });
    }

    std::string sine (const std::string& name, double seconds, double frequency)
    {
        return write (name, seconds, [=] (double t) { return 0.5 * std::sin (juce::MathConstants<double>::twoPi * frequency * t); });
    }

    template <class Function>
    std::string write (const std::string& name, double seconds, Function&& valueAt)
    {
        const auto file = folder.getChildFile (juce::String (name));
        juce::AudioBuffer<float> audio (1, juce::roundToInt (seconds * 44100.0));
        for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample (0, i, (float) valueAt (i / 44100.0));

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
        return file.getFullPathName().toStdString();
    }

    /** Exports the song and gives its left channel. */
    std::vector<float> play()
    {
        const auto file = folder.getChildFile ("export.wav");
        ExportOptions options;
        options.file = file;
        options.sampleRate = 44100;
        auto job = Export::create (session.project(), options);
        if (! job) FAIL (job.error().message);
        if (const auto status = (*job)->renderNow(); ! status) FAIL (status.error().message);

        juce::WavAudioFormat wav;
        const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return { audio.getReadPointer (0), audio.getReadPointer (0) + audio.getNumSamples() };
    }

    static double at (const std::vector<float>& audio, double seconds)
    {
        const auto i = (std::size_t) juce::roundToInt (seconds * 44100.0);
        return i < audio.size() ? audio[i] : 0.0;
    }

    /** By counting upward crossings of zero. */
    static double frequency (const std::vector<float>& audio, double from, double to)
    {
        int crossings = 0;
        const auto last = std::min (audio.size(), (std::size_t) (to * 44100.0));
        for (auto i = (std::size_t) (from * 44100.0) + 1; i < last; ++i) crossings += audio[i - 1] < 0 && audio[i] >= 0;
        return crossings / (to - from);
    }

    clips::Clip clip (int number)       { return clips::find (session.project(), number); }
};

constexpr auto beat = notation::ticksPerBeat;
}

TEST_CASE_METHOD (Fixture, "an audio clip plays its file where it is put", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + ramp() + "', at=1.3)");      // the song runs at 120 bpm
    CHECK (clip (1).start == 2 * beat);
    CHECK (clip (1).length == 4 * beat);

    const auto audio = play();
    CHECK (at (audio, 0.9) == Approx (0.0).margin (0.001));
    CHECK (at (audio, 1.5) == Approx (0.2).margin (0.005));
    CHECK (at (audio, 2.5) == Approx (0.6).margin (0.005));

    run ("c1.gain = -6dB");
    CHECK (at (play(), 2.5) == Approx (0.6 * 0.501).margin (0.005));
    run ("c1.gain = 0dB; c1.fadeIn = 1s");
    CHECK (at (play(), 1.25) < 0.08);
    run ("c1.mute = on; clip.add(t1, at=1, len=8, notes='')");
    CHECK (at (play(), 1.5) == Approx (0.0).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "trimming an audio clip leaves its sound in place and stops at the file's ends", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + ramp() + "', at=2)");
    run ("clip.trim(c1, start=2.2, end=2.4)");
    CHECK (get ("c1.offset") == "c1.offset=0.5s");
    auto audio = play();
    CHECK (at (audio, 2.4) == Approx (0.0).margin (0.001));
    CHECK (at (audio, 3.0) == Approx (0.4).margin (0.005));

    const auto outcome = run ("clip.trim(c1, start=1, end=9)");
    CHECK (outcome.notices.size() == 1);
    CHECK (clip (1).start == 4 * beat);
    CHECK (clip (1).length == 4 * beat);
    CHECK (at (play(), 3.0) == Approx (0.4).margin (0.005));
}

TEST_CASE_METHOD (Fixture, "splitting, copying and moving audio clips keeps what each plays", "[clips]")
{
    run ("t = track.add('Loop'); u = track.add('Other'); audio.add(t, '" + ramp() + "', at=1)");
    const auto whole = play();
    run ("clip.split(c1, at=1.3)");
    CHECK (clip (1).length == 2 * beat);
    CHECK (clip (2).start == 2 * beat);
    const auto halves = play();
    for (double t : { 0.3, 0.7, 1.2, 1.9 }) CHECK (at (halves, t) == Approx (at (whole, t)).margin (0.002));

    run ("clip.copy(c2, to=3)");
    CHECK (clip (3).start == 8 * beat);
    CHECK (at (play(), 4.5) == Approx (0.6).margin (0.005));

    run ("clip.move(c3, to=2, track=t2)");
    CHECK (clip (3).audio->getTrack() == session.project().track (2));
    CHECK (at (play(), 2.5) == Approx (0.6).margin (0.005));

    CHECK (contains (errorFrom ("clip.unique(c1)"), "is an audio clip"));
    CHECK (contains (errorFrom ("notes.set(c1, 'C4: 1')"), "is an audio clip"));
    run ("clip.delete([c1, c2, c3])");
    CHECK (clips::all (session.project()).empty());
}

TEST_CASE_METHOD (Fixture, "note clips and audio clips are listed together in the order of the song", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + ramp() + "', at=3); clip.add(t, at=1, notes='1'); clip.add(t, at=5, notes='1')");
    std::vector<Ref> order;
    for (auto& c : clips::all (session.project())) order.push_back ({ Kind::clip, c.number });
    REQUIRE (order.size() == 3);
    CHECK (clips::find (session.project(), order[1].number).audio != nullptr);

    const auto found = clips::find (session.project(), std::vector { order[2].number, 99, order[0].number });
    REQUIRE (found.size() == 3);
    CHECK (found[0].start == 16 * beat);
    CHECK (found[1].number == 0);
    CHECK (found[2].start == 0);
    CHECK (contains (errorFrom (order[0].toString() + ".gain = 2dB"), "only audio clips have"));
}

TEST_CASE_METHOD (Fixture, "a clip that follows the song is stretched and keeps its pitch", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + sine ("tone 120bpm.wav", 2.0, 441.0) + "', at=1)");
    CHECK (get ("c1.follow") == "c1.follow=on");
    CHECK (clip (1).length == 4 * beat);

    run ("song.tempo = 90");
    CHECK (clip (1).length == 4 * beat);
    const auto slower = play();
    CHECK (std::abs (frequency (slower, 0.5, 2.4) - 441.0) < 5.0);

    run ("c1.pitch = 12");
    CHECK (std::abs (frequency (play(), 0.5, 2.4) - 882.0) < 10.0);

    // It loops, so it can be longer than the file.
    run ("c1.len = 8");
    CHECK (clip (1).length == 8 * beat);
    CHECK (std::abs (frequency (play(), 3.0, 5.0) - 882.0) < 15.0);
}

TEST_CASE_METHOD (Fixture, "the speed changes the length, and the pitch only if asked", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + sine ("tone.wav", 2.0, 441.0) + "', at=1)");
    CHECK (get ("c1.follow") == "c1.follow=off");
    run ("c1.speed = 50%");
    CHECK (clip (1).length == 8 * beat);
    CHECK (std::abs (frequency (play(), 1.0, 3.0) - 441.0) < 5.0);

    run ("c1.keepPitch = off");
    CHECK (std::abs (frequency (play(), 1.0, 3.0) - 220.5) < 3.0);
    run ("c1.pitch = 12");
    CHECK (get ("c1.pitch") == "c1.pitch=12st");
    CHECK (std::abs (frequency (play(), 1.0, 3.0) - 441.0) < 5.0);
}

TEST_CASE_METHOD (Fixture, "reversing plays the same part backward", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + ramp() + "', at=1)");
    run ("clip.trim(c1, end=1.3)");         // the first second
    run ("c1.reverse = on");
    CHECK (clip (1).length == 2 * beat);
    const auto audio = play();
    CHECK (at (audio, 0.25) == Approx (0.3).margin (0.01));
    CHECK (at (audio, 0.75) == Approx (0.1).margin (0.01));
    REQUIRE (session.undo());
    CHECK (at (play(), 0.75) == Approx (0.3).margin (0.01));
}

TEST_CASE_METHOD (Fixture, "a project with audio clips can be saved, moved and opened", "[clips]")
{
    const auto one = folder.getChildFile ("one"), two = folder.getChildFile ("two");
    one.createDirectory();
    ramp ("one/ramp.wav");
    run ("t = track.add('Loop'); audio.add(t, '" + one.getChildFile ("ramp.wav").getFullPathName().toStdString() + "', at=1)");
    run ("c1.gain = -3dB; clip.trim(c1, start=1.2)");
    const auto before = get ("c1");
    REQUIRE (projectfile::save (session.project(), one.getChildFile ("Song.song")));
    REQUIRE (one.moveFileTo (two));
    CHECK (projectfile::missingFiles (session.project()).size() == 1);

    auto opened = projectfile::open (*engine, two.getChildFile ("Song.song"));
    REQUIRE (opened);
    CHECK (projectfile::missingFiles (**opened).empty());
    const auto clip = clips::find (**opened, 1);
    REQUIRE (clip.audio != nullptr);
    CHECK (audioclips::fileOf (*clip.audio) == two.getChildFile ("ramp.wav"));
    CHECK (clip.audio->getGainDB() == Approx (-3.0));
    CHECK (audioclips::readingOf (*clip.audio).offset == Approx (0.5));
}

TEST_CASE_METHOD (Fixture, "agents only place files they may use, and don't learn which exist", "[clips]")
{
    const auto file = ramp();
    run ("track.add('Loop')");
    commands::Session::ScriptOptions options;
    options.author = "agent";
    options.mayUseFile = [] (const juce::File&) { return false; };
    const auto existing = errorFrom ("audio.add(t1, '" + file + "', at=1)", options);
    CHECK (contains (existing, "agents may not use files there"));
    CHECK (errorFrom ("audio.add(t1, '" + file + "x', at=1)", options) == existing);
}

TEST_CASE_METHOD (Fixture, "copying a track gives its audio clips numbers of their own", "[clips]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + ramp() + "', at=1); track.copy(t)");
    REQUIRE (clips::all (session.project()).size() == 2);
    run ("c2.start = 3");
    CHECK (clip (1).start == 0);
    CHECK (clip (2).start == 8 * beat);
}

TEST_CASE_METHOD (Fixture, "over=cut takes away what a clip covers on its track, for notes and audio alike", "[clips][overlap]")
{
    const auto all = [&]
    {
        std::string text;
        for (auto& c : clips::all (session.project()))
            text += std::to_string (c.number) + ":" + std::to_string (c.start / beat) + ".." + std::to_string (c.end() / beat) + " ";
        return text;
    };

    run ("t = track.add('Loop'); u = track.add('Other'); p = pattern.add(t, len=1bar, notes='1 3'); clip.place(p, at=1, len=4bar); clip.place(p, at=6, len=1bar); clip.add(u, at=1, len=4bar, notes='1')");
    CHECK (all() == "1:0..16 3:0..16 2:20..24 ");

    run ("clip.move(c2, to=2)");
    CHECK (all() == "1:0..16 3:0..16 2:4..8 ");             // both play, unless it is asked for
    REQUIRE (session.undo());

    run ("clip.move(c2, to=2, over=cut)");
    CHECK (all() == "1:0..4 3:0..16 2:4..8 4:8..16 ");      // the middle is taken out
    CHECK (clip (4).notes.offset == 0);
    REQUIRE (session.undo());
    CHECK (all() == "1:0..16 3:0..16 2:20..24 ");

    run ("clip.trim(c2, start=4, over=cut)");
    CHECK (all() == "1:0..12 3:0..16 2:12..24 ");
    REQUIRE (session.undo());

    run ("clip.place(pat1, at=1, len=5bar, over=cut)");
    CHECK (all() == "3:0..16 5:0..20 2:20..24 ");           // nothing of it is left
    REQUIRE (session.undo());

    run ("audio.add(t1, '" + ramp() + "', at=2, over=cut)");
    CHECK (all() == "1:0..4 3:0..16 6:4..8 7:8..16 2:20..24 ");
    run ("clip.copy(c2, to=2.3, over=cut)");
    CHECK (clip (6).end() == 6 * beat);
    CHECK (contains (errorFrom ("clip.move(c2, to=2, over=both)"), "over is cut, fade or keep"));
}
