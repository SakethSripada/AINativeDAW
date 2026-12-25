#include "commands/SessionFixture.h"
#include "commands/RenderJobs.h"
#include "engine/TrackRender.h"
#include "model/Clips.h"
#include <catch2/catch_approx.hpp>
#include <complex>

using namespace daw;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

/** A drum track with effects, one of which looks ahead, and a tone on a second track. */
struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("render"), tone = folder.getChildFile ("tone.wav");

    Fixture()
    {
        REQUIRE (folder.createDirectory());
        engine->getDeviceManager().deviceManager.closeAudioDevice();       // or recordings would have its rate, and not the one these tests compare at
        session.project().edit().editFileRetriever = [file = folder.getChildFile ("Song.song")] { return file; };
        std::vector<float> samples (2 * 44100);
        for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = 0.3f * std::sin ((float) i * 0.05f);
        test::writeAudio (tone, samples);
        run ("song.tempo = 120; k = track.add('Kick'); d = device.add(k, 'drum'); l = device.add(k, 'limiter'); r = device.add(k, 'delay'); "
             "c = clip.add(k, at=2, len=2bar, notes='1 2 3 4'); k.vol = -3dB; k.pan = 0.3; "
             "s = track.add('Tone'); a = audio.add(s, '" + tone.getFullPathName().toStdString() + "', at=2); a.follow = off");
        flushed();                                      // rendering takes a state as saving does, which leaves the engine's own notes in it
    }

    ~Fixture()      { folder.deleteRecursively(); }

    /** The loudest difference between two renders, in dB below the louder of them. */
    static double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
    {
        float worst = 0, loudest = 1.0e-9f;
        int place = 0, first = -1, last = -1, number = 0;
        for (int c = 0; c < a.getNumChannels(); ++c) loudest = std::max (loudest, a.getMagnitude (c, from, a.getNumSamples() - from));
        for (int i = from; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i)
            for (int c = 0; c < a.getNumChannels(); ++c)
            {
                const float off = std::abs (a.getSample (c, i) - b.getSample (c, i));
                if (off > worst) { worst = off; place = i; }
                if (off > loudest * 0.0001f) { if (first < 0) first = i; last = i; ++number; }
            }
        UNSCOPED_INFO ("the most at sample " << place << ", " << a.getSample (0, place) << " became " << b.getSample (0, place)
                        << "; " << number << " samples are off, from " << first << " to " << last);
        return juce::Decibels::gainToDecibels ((double) worst / loudest);
    }

    juce::AudioBuffer<float> song()     { return renderAudio (session.project(), { .to = 12, .bitDepth = 24 }); }
    int files() const                   { return folder.getChildFile ("Rendered").getNumberOfChildFiles (juce::File::findFiles); }
};
}

TEST_CASE_METHOD (Fixture, "a song is rendered the same every time", "[render]")
{
    const auto first = song(), second = song(), third = song();
    CHECK (difference (first, second) < -90);
    CHECK (difference (second, third) < -90);
}

TEST_CASE_METHOD (Fixture, "a frozen track sounds the same, and is itself again after that", "[render]")
{
    const auto before = song();
    const auto stateBefore = saved (session.project());
    run ("t1.frozen = on");
    CHECK (valueOf ("t1.frozen") == "on");
    CHECK (files() == 1);
    CHECK (difference (before, song()) < -60);

    // Nothing but the recording plays: without it there is only the tone.
    CHECK (clips::find (session.project(), 1).mute);
    run ("c3.mute = on; t2.mute = on");
    CHECK (song().getMagnitude (0, 12 * 44100) < 0.001f);
    REQUIRE (session.undo());

    run ("t1.frozen = off");
    CHECK (valueOf ("t1.frozen") == "off");
    CHECK (firstDifference (saved (session.project()), stateBefore) == "");
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (firstDifference (saved (session.project()), stateBefore) == "");
    REQUIRE (session.redo());
    CHECK (difference (before, song()) < -60);
}

TEST_CASE_METHOD (Fixture, "what was off before a track was frozen stays off", "[render]")
{
    run ("d2.active = off; e = clip.add(t1, at=5, notes='1'); e.mute = on; t1.frozen = on; t1.frozen = off");
    CHECK (valueOf ("d2.active") == "off");
    CHECK (valueOf ("c3.mute") == "on");
    CHECK (valueOf ("c1.mute") == "off");
    CHECK (contains (errorFrom ("g = track.group('All', [t1]); g.frozen = on"), "is a group"));
}

TEST_CASE_METHOD (Fixture, "bounced clips play from a new track with their tail and at the same time", "[render]")
{
    const auto before = song();
    const auto outcome = run ("b = clip.bounce(c1)");
    CHECK (clips::find (session.project(), 1).mute);
    CHECK (contains (get ("t3"), "Kick bounced"));
    CHECK (valueOf ("t3.vol") == "-3dB");
    const auto clip = clips::find (session.project(), 3);
    REQUIRE (clip.audio != nullptr);
    CHECK (clip.start == 4 * beat);
    CHECK (clip.length > 8 * beat);                     // the echoes
    CHECK (difference (before, song()) < -60);

    REQUIRE (session.undo());
    CHECK (difference (before, song()) < -90);
}

TEST_CASE_METHOD (Fixture, "an audio clip is made into a new file where it is", "[render]")
{
    run ("a2 = device.add(t2, 'saturator'); a2.active = on; c2.pitch = 3; c2.gain = -6dB; c2.fadeIn = 100ms");
    const auto before = song();
    run ("clip.bounce(c2, effects=off)");
    CHECK (clips::find (session.project(), 2).number == 0);
    const auto clip = clips::find (session.project(), 3);
    REQUIRE (clip.audio != nullptr);
    CHECK (clip.start == 4 * beat);
    CHECK (clip.length == Approx (4 * beat).margin (20));
    CHECK (valueOf ("c3.pitch") == "0st");
    CHECK (valueOf ("c3.gain") == "0dB");
    CHECK (difference (before, song()) < -55);
    CHECK (contains (errorFrom ("clip.bounce(c1, effects=off)"), "has notes"));

    // Turned around, it is loud at the end, where the fade was.
    run ("c3.reverse = on; clip.bounce(c3, effects=off)");
    const auto file = audioclips::fileOf (*clips::find (session.project(), 4).audio);
    const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    CHECK (audio.getMagnitude (1000, 2000) > 0.1f);
    CHECK (audio.getMagnitude (audio.getNumSamples() - 500, 400) < 0.02f);
}

TEST_CASE_METHOD (Fixture, "tracks are rendered together as they are heard", "[render]")
{
    run ("g = track.group('Both', [t1, t2]); g.vol = -6dB; e = device.add(g, 'compressor')");
    const auto before = song();
    run ("track.render(t3, name='Print')");
    CHECK (contains (get ("t4"), "Print"));
    CHECK (clips::find (session.project(), 1).mute == false);
    run ("t4.mute = on");
    CHECK (difference (before, song()) < -60);

    run ("track.render([t2], bars=2..3)");
    const auto clip = clips::find (session.project(), 4);
    CHECK (clip.start == 4 * beat);
    CHECK (clip.length == 4 * beat);
}

TEST_CASE_METHOD (Fixture, "what can't be heard isn't rendered", "[render]")
{
    run ("e = track.add('Empty')");
    CHECK (contains (errorFrom ("t3.frozen = on"), "no clips"));
    CHECK (contains (errorFrom ("track.render(t3)"), "no clips"));
    CHECK (contains (errorFrom ("e = clip.add(t3, at=1, notes='1'); clip.bounce(e)"), "silent"));
    CHECK (files() == 0);
    run ("t1.frozen = on", { .mode = commands::Session::Mode::check });
    CHECK (files() == 0);
}

TEST_CASE_METHOD (Fixture, "a clip is split into tones and hits that are the clip again together", "[render]")
{
    // A tone with a click every half second.
    auto file = folder.getChildFile ("both.wav");
    std::vector<float> samples (2 * 44100);
    juce::Random random (3);
    for (int i = 0; i < (int) samples.size(); ++i)
        samples[(std::size_t) i] = 0.2f * std::sin ((float) i * 0.05f) + 0.5f * (random.nextFloat() - 0.5f) * std::exp (-(float) (i % 22050) / 100.0f);
    test::writeAudio (file, samples);
    run ("t1.mute = on; clip.delete(c2); b = audio.add(t2, '" + file.getFullPathName().toStdString() + "', at=1); b.follow = off; t2.vol = -3dB");
    const auto before = song();
    const auto stateBefore = saved (session.project());

    run ("audio.split(c3, into=hits)");
    CHECK (contains (get ("t3"), "tones"));
    CHECK (contains (get ("t4"), "hits"));
    CHECK (valueOf ("t4.vol") == "-3dB");
    CHECK (valueOf ("c3.mute") == "on");
    CHECK (difference (before, song()) < -60);

    // The tone is on one track and the clicks are on the other.
    const auto energy = [] (const juce::AudioBuffer<float>& audio, int from) { return audio.getRMSLevel (0, from, 400); };
    run ("t4.mute = on");
    CHECK (energy (song(), 30000) > 0.9f * energy (before, 30000));
    run ("t4.mute = off; t3.mute = on");
    CHECK (energy (song(), 22050) > 0.3f * energy (before, 22050));        // of which the click is less than half
    CHECK (energy (song(), 30000) < 0.1f * energy (before, 30000));

    for (int i = 0; i < 3; ++i) REQUIRE (session.undo());
    CHECK (firstDifference (saved (session.project()), stateBefore) == "");
    CHECK (contains (errorFrom ("audio.split(c3, into=center)"), "one channel"));
    CHECK (contains (errorFrom ("audio.split(c3, into=voice)"), "hits or center"));
    CHECK (contains (errorFrom ("audio.split(c1, into=hits)"), "has notes"));
}

TEST_CASE_METHOD (Fixture, "a clip is split into its center and its sides", "[render]")
{
    auto file = folder.getChildFile ("wide.wav");
    juce::AudioBuffer<float> audio (2, 2 * 44100);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const float middle = 0.2f * std::sin ((float) i * 0.05f);
        audio.setSample (0, i, middle + 0.2f * std::sin ((float) i * 0.21f));
        audio.setSample (1, i, middle + 0.2f * std::sin ((float) i * 0.33f));
    }
    {
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
    }

    run ("t1.mute = on; clip.delete(c2); b = audio.add(t2, '" + file.getFullPathName().toStdString() + "', at=1); b.follow = off");
    const auto before = song();
    run ("audio.split(c3, into=center)");
    CHECK (contains (get ("t3"), "center"));
    CHECK (contains (get ("t4"), "sides"));
    CHECK (difference (before, song()) < -60);

    // Correlates each side with the tone in the middle.
    const auto middleIn = [] (const juce::AudioBuffer<float>& a, int channel)
    {
        std::complex<double> sum;
        for (int i = 20000; i < 60000; ++i) sum += (double) a.getSample (channel, i) * std::polar (1.0, -0.05 * i);
        return std::abs (sum) / 20000.0;
    };
    run ("t4.mute = on");
    CHECK (middleIn (song(), 0) > 0.7 * middleIn (before, 0));
    run ("t4.mute = off; t3.mute = on");
    CHECK (middleIn (song(), 0) < 0.3 * middleIn (before, 0));
    CHECK (song().getRMSLevel (1, 20000, 40000) > 0.1f);
}

TEST_CASE_METHOD (Fixture, "a track whose file is gone isn't rendered, and doesn't hold up the others", "[render]")
{
    song();                                                 // the engine has the file open now, which Windows doesn't let anyone delete
   #if JUCE_WINDOWS
    engine->getAudioFileManager().releaseAllFiles();
   #endif
    REQUIRE (tone.deleteFile());
    CHECK (contains (errorFrom ("clip.bounce(c2)"), "the file of 'tone' is missing"));
    CHECK (contains (errorFrom ("t2.frozen = on"), "the file of 'tone' is missing"));
    CHECK (files() == 0);
    run ("t1.frozen = on");
    CHECK (files() == 1);
}

TEST_CASE_METHOD (Fixture, "a track in a muted group can be frozen", "[render]")
{
    run ("g = track.group('All', [t1]); g.mute = on; t1.frozen = on; g.mute = off");
    CHECK (song().getMagnitude (0, 4 * 44100) > 0.05f);
}

TEST_CASE_METHOD (Fixture, "a clip that leaves a frozen track is heard again", "[render]")
{
    run ("t2.frozen = on; u = track.add('Other'); clip.move(c2, to=5, track=u)");
    CHECK (valueOf ("c2.mute") == "off");
    CHECK (valueOf ("t3.frozen") == "off");
    CHECK (valueOf ("t2.frozen") == "on");
    CHECK (contains (errorFrom ("clip.bounce(c3)"), "is frozen"));
    CHECK (contains (errorFrom ("audio.split(c3, into=hits)"), "is frozen"));

    run ("t3.frozen = on; t2.frozen = off");
    CHECK (valueOf ("t3.frozen") == "on");
    CHECK (valueOf ("c2.mute") == "on");
}

TEST_CASE_METHOD (Fixture, "a step that fails leaves no files behind", "[render]")
{
    CHECK (contains (errorFrom ("b = clip.bounce(c2); b.gain = loud"), "loud"));
    CHECK (files() == 0);
    run ("clip.bounce([c2, c2], effects=off)");
    CHECK (files() == 1);
}

TEST_CASE_METHOD (Fixture, "only what a clip plays is split, and it stays in time", "[render]")
{
    auto file = folder.getChildFile ("long.wav");
    std::vector<float> samples (60 * 44100);
    juce::Random random (5);
    for (int i = 0; i < (int) samples.size(); ++i) samples[(std::size_t) i] = 0.2f * std::sin ((float) i * 0.05f) + 0.4f * (random.nextFloat() - 0.5f) * std::exp (-(float) (i % 20000) / 300.0f);
    test::writeAudio (file, samples);
    run ("t1.mute = on; clip.delete(c2); b = audio.add(t2, '" + file.getFullPathName().toStdString() + "', at=1)");

    // The way a freeze does it, as that can turn files around.
    const auto heard = [&]
    {
        const auto result = folder.getChildFile ("heard.wav");
        std::vector<int> tracks;
        for (auto* track : session.project().tracks()) if (const int n = Project::numberOf (track->state); n > 1) tracks.push_back (n);
        const auto done = renderTracks (session.project(), { .tracks = tracks, .from = 0, .to = 8 * beat, .ringsOut = false }, result);
        INFO ((done ? std::string() : done.error().message));
        REQUIRE (done);
        const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (result.createInputStream().release(), true));
        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.1f);
        return audio;
    };

    for (auto* reading : { "c3.follow = off", "c3.follow = on; c3.warp = '10s=1 20s=19 40s=65'", "c3.follow = off; c3.reverse = on", "c3.loop = on; c3.loopFrom = 21s; c3.loopTo = 23s" })
    {
        INFO (reading);
        run (std::string (reading) + "; c3.offset = 22s; c3.len = 2bar");
        const auto before = heard();
        run ("audio.split(c3, into=hits)");
        CHECK (difference (before, heard()) < -40);
        for (auto& piece : folder.getChildFile ("Rendered").findChildFiles (juce::File::findFiles, false)) CHECK (piece.getSize() < 20 * 44100 * 4);
        REQUIRE (session.undo());
        REQUIRE (session.undo());
    }
}

TEST_CASE_METHOD (Fixture, "a file that a clip plays is no more open to agents than any other", "[render]")
{
    commands::Session::ScriptOptions limited;
    limited.mayUseFile = [] (const juce::File&) { return false; };
    REQUIRE (tone.deleteFile());
    const auto done = session.run ("w = device.add(t2, 'wavetable'); device.saveTable(w, '" + tone.getFullPathName().toStdString() + "')", limited);
    REQUIRE (! done);
    CHECK (contains (done.error().message, "may not use files there"));
    CHECK_FALSE (tone.existsAsFile());
}

TEST_CASE_METHOD (Fixture, "a return is rendered with what is sent to it", "[render]")
{
    run ("t1.mute = on; r = track.add('Return'); send.add(t2, to=r)");
    const auto together = song();
    run ("track.render(t3)");
    run ("t2.mute = on; t3.mute = on");
    const auto alone = song();
    CHECK (alone.getMagnitude (0, alone.getNumSamples()) > 0.1f);
    CHECK (together.getMagnitude (0, together.getNumSamples()) > 1.5f * alone.getMagnitude (0, alone.getNumSamples()));

    // What the user has muted sends nothing.
    CHECK (contains (errorFrom ("track.render(t3)"), "silent"));
}

TEST_CASE_METHOD (Fixture, "notes of a frozen track aren't bounced", "[render]")
{
    run ("t1.frozen = on");
    CHECK (contains (errorFrom ("clip.bounce(c1)"), "is frozen"));
}

namespace
{
struct Background : Fixture
{
    std::optional<Result<commands::Session::Outcome>> over;

    Status start (const std::string& script)
    {
        over.reset();
        return session.renderJobs().start (script, { "Record", "user" }, [this] (auto& outcome) { over = outcome; juce::MessageManager::getInstance()->stopDispatchLoop(); });
    }

    /** Once in a test, as the message loop runs only once. */
    void wait()
    {
        juce::TimedCallback limit ([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
        limit.startTimer (60000);
        juce::MessageManager::getInstance()->runDispatchLoop();
        REQUIRE (over);
    }
};
}

TEST_CASE_METHOD (Background, "parts of the song are recorded in the background and come as one step", "[render]")
{
    const auto before = song();
    const auto revision = session.revision();
    const auto started = start ("t1.vol = -6dB; b = clip.bounce(c1); b.gain = 6dB; audio.split(c2, into=hits)");
    INFO ((started ? std::string() : started.error().message));
    REQUIRE (started);
    CHECK (session.renderJobs().isBusy());
    CHECK (session.revision() == revision);
    CHECK (valueOf ("t1.vol") == "-3dB");
    CHECK (contains (errorFrom ("t1.vol = loud"), "loud"));                     // others go on meanwhile
    CHECK_FALSE (start ("t2.frozen = on"));

    // What doesn't matter for the recording can change.
    run ("t2.vol = -1dB; t1.name = 'Boom'");
    wait();
    INFO ((*over ? std::string() : over->error().message));
    REQUIRE (*over);
    CHECK_FALSE (session.renderJobs().isBusy());
    CHECK (contains (session.renderJobs().status(), "finished"));
    CHECK (session.revision() == revision + 2);
    CHECK (valueOf ("t1.vol") == "-6dB");
    CHECK (files() == 3);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (difference (before, song()) < -90);
}

TEST_CASE_METHOD (Background, "a recording of tracks that have changed meanwhile isn't used", "[render]")
{
    REQUIRE (start ("t1.frozen = on"));
    run ("l1 = device.add(t1, 'saturator')");
    wait();
    REQUIRE (! *over);
    CHECK (contains (over->error().message, "have changed"));
    CHECK (valueOf ("t1.frozen") == "off");
    CHECK (files() == 0);
}

TEST_CASE_METHOD (Background, "a recording can be canceled, and nothing is left of it", "[render]")
{
    REQUIRE (start ("t1.frozen = on"));
    session.renderJobs().cancel();
    wait();
    REQUIRE (! *over);
    CHECK (contains (over->error().message, "canceled"));
    CHECK (files() == 0);
    CHECK (contains (start ("clip.bounce(c9)").error().message, "no c9"));

    // Closing the project does it too.
    REQUIRE (start ("t1.frozen = on"));
}

TEST_CASE_METHOD (Fixture, "a cut in the middle of a sound clicks neither together nor alone", "[render]")
{
    // The largest step from one sample to the next, before the file ends. The tone itself takes small ones.
    const auto step = [] (const juce::AudioBuffer<float>& audio)
    {
        float most = 0;
        for (int i = 1; i < std::min (audio.getNumSamples(), 11 * 44100); ++i) most = std::max (most, std::abs (audio.getSample (0, i) - audio.getSample (0, i - 1)));
        return most;
    };

    // Low, so that a step stands out, and cut where it is loud.
    auto file = folder.getChildFile ("low.wav");
    std::vector<float> samples (4 * 44100);
    for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = 0.5f * std::sin ((float) i * 0.01f) * std::min (1.0f, (float) (samples.size() - i) / 2000.0f);
    test::writeAudio (file, samples);
    run ("t1.mute = on; clip.delete(c2); b = audio.add(t2, '" + file.getFullPathName().toStdString() + "', at=1); b.follow = off");
    const auto whole = song();
    CHECK (step (whole) < 0.01f);

    const auto parts = run ("m = clip.split(c3, at=1.2+300t); e = clip.split(m, at=1.4+200t)").bindings;
    const auto middle = parts.at ("m").toString(), end = parts.at ("e").toString();
    CHECK (difference (whole, song()) < -90);
    run ("clip.delete(" + middle + ")");
    CHECK (step (song()) < 0.05f);
    run ("clip.move(" + end + ", to=4)");
    CHECK (step (song()) < 0.05f);

    // A hit at the start of a clip is still there within a millisecond.
    const auto alone = song();
    const int start = 6 * 44100;
    CHECK (alone.getMagnitude (start, 44) > 0.8f * std::abs (alone.getSample (0, start + 44)));
}
