#include "ChangingSong.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "model/Clips.h"
#include "model/SongTime.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
/** Clips that start inside their pattern or file, where the tempo has changed shortly before. */
struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("offsets");

    Fixture()       { REQUIRE (folder.createDirectory()); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string clicks (const std::vector<double>& times, double seconds)
    {
        std::vector<float> audio ((std::size_t) juce::roundToInt (seconds * 44100));
        for (double t : times)
            for (int i = 0; i < 100; ++i) audio[(std::size_t) (juce::roundToInt (t * 44100) + i - 50)] = 0.8f * std::exp (-(float) std::abs (i - 50) / 8.0f);

        const auto file = folder.getChildFile ("clicks.wav");
        test::writeAudio (file, audio);
        return file.getFullPathName().toStdString();
    }

    std::vector<double> beatsPlayed()
    {
        std::vector<double> beats;
        for (auto& e : render (session.project())) beats.push_back (session.project().edit().tempoSequence.toBeats (te::TimePosition::fromSeconds (e.seconds)).inBeats());
        return beats;
    }

    juce::AudioBuffer<float> exported()
    {
        ExportOptions options;
        options.file = folder.getChildFile ("song.wav");
        options.sampleRate = 44100;
        options.ending = ExportOptions::Ending::cut;
        const auto job = Export::create (session.project(), options);
        if (! job) FAIL (job.error().message);
        REQUIRE ((*job)->renderNow());
        juce::WavAudioFormat wav;
        const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor ((*job)->files().front().createInputStream().release(), true));
        juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    }

    /** How far the clicks are at most from where the clip should play them, in milliseconds. */
    double worst (const juce::AudioBuffer<float>& audio, const std::vector<double>& times)
    {
        double most = 0;
        int count = 0;

        for (auto& c : clips::all (session.project()))
        {
            const auto timing = audioclips::timingOf (*c.audio);
            const double total = audioclips::fileSeconds (*c.audio);

            for (double t : times)
            {
                const double at = timing.ticksAt (audioclips::readingOf (*c.audio).reversed ? total - t : t);
                if (at < (double) c.start + 200 || at > (double) c.end() - 200) continue;
                const double expected = songtime::toTime (session.project().edit(), std::llround (at)).inSeconds();
                const int from = juce::roundToInt ((expected - 0.08) * 44100), end = std::min (audio.getNumSamples(), juce::roundToInt ((expected + 0.08) * 44100));
                int loudest = std::max (0, from);
                for (int i = loudest; i < end; ++i) if (std::abs (audio.getSample (0, i)) > std::abs (audio.getSample (0, loudest))) loudest = i;
                most = std::max (most, std::abs (audio.getSample (0, loudest)) > 0.05f ? std::abs (loudest / 44100.0 - expected) * 1000.0 : 1000.0);
                ++count;
            }
        }

        REQUIRE (count > 4);
        return most;
    }
};
}

TEST_CASE_METHOD (Fixture, "a note clip that is cut after a tempo change plays on as before", "[tempo][clips]")
{
    run ("song.tempo = 100; tempo.set(at=2, bpm=130); t = track.add('Keys'); clip.add(t, at=1, len=16, notes='C4: 1 2 3 4.25 | 1 2 3 4 | 1 2 3 4.25 | 1 2 3.5')");
    const auto before = beatsPlayed();
    REQUIRE (before.size() == 15);
    run ("clip.split(c1, at=2.3)");
    CHECK (contains (get ("c2"), "offset=6\n"));
    const auto after = beatsPlayed();
    REQUIRE (after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) CHECK (after[i] == Approx (before[i]).margin (0.002));

    // Going away and coming back changes nothing, however often.
    const auto clip = get ("c2");
    run ("clip.move(c2, to=9); clip.move(c2, to=1.2); clip.move(c2, to=2.3)");
    CHECK (get ("c2") == clip);
}

TEST_CASE_METHOD (Fixture, "a trimmed clip keeps its place in the pattern when the tempo changes before it", "[tempo][clips]")
{
    run ("song.tempo = 100; t = track.add('Keys'); clip.add(t, at=1, len=16, notes='C4: 1 | 2 | 1 | 1')");
    run ("clip.trim(c1, start=2)");
    const auto before = get ("c1");
    CHECK (contains (before, "offset=4"));
    run ("tempo.set(at=2, bpm=130)");
    CHECK (get ("c1") == before);
    run ("tempo.set(at=1.3, bpm=60, over=6)");
    CHECK (get ("c1") == before);
    const auto beats = beatsPlayed();
    CHECK (beats.front() == Approx (5.0).margin (0.002));
}

TEST_CASE_METHOD (Fixture, "audio that is cut after tempo changes plays on in time", "[tempo][clips]")
{
    std::vector<double> times;
    for (double t = 0.31, step = 0.41; t < 11.5; t += step, step = step > 0.6 ? 0.37 : step * 1.09) times.push_back (t);
    run ("song.tempo = 100; t = track.add('Clicks'); audio.add(t, '" + clicks (times, 12.0) + "', at=1, tempo=110)");

    SECTION ("at once")         { run ("tempo.set(at=2, bpm=130); clip.split(c1, at=2.3)"); }
    SECTION ("in a glide")      { run ("tempo.set(at=1, bpm=150, over=8bar); clip.split(c1, at=2.2)"); run ("clip.split(c2, at=4.3)"); }
    SECTION ("by its offset")   { run ("tempo.set(at=2, bpm=130); c1.loop = off; clip.move(c1, to=2); c1.offset = 1.5"); }

    const double live = worst (renderAudio (session.project()), times), written = worst (exported(), times);
    INFO (live << " ms, exported " << written << " ms");
    CHECK (live < 4.0);
    CHECK (written < 4.0);
}

TEST_CASE_METHOD (Fixture, "a reversed clip with markers is exported in time", "[clips][export]")
{
    std::vector<double> times;
    std::string markers;

    for (double t = 0.5, step = 0.7; t < 9.5; t += step, step *= 0.96)
    {
        times.push_back (t);
        markers += juce::String (t, 5).toStdString() + "s=" + std::to_string (times.size()) + " ";
    }

    run ("song.tempo = 110; t = track.add('Clicks'); c = audio.add(t, '" + clicks (times, 10.0) + "', at=1); c.warp = '" + markers + "'; c.reverse = on");
    const double most = worst (exported(), times);
    INFO (most << " ms");
    CHECK (most < 4.0);

    run ("tempo.set(at=2, bpm=140); clip.split(c1, at=2.4); clip.trim(c1, start=1.3)");
    const double cut = worst (exported(), times);
    INFO ("cut: " << cut << " ms");
    CHECK (cut < 6.0);
}

TEST_CASE_METHOD (Fixture, "saving inside a glide doesn't move what a clip plays", "[tempo][project]")
{
    run ("song.tempo = 69; tempo.set(at=2, bpm=150, over=20bar); t = track.add('Clicks')");
    const auto path = clicks ({ 1.5 }, 2.0);
    std::string script;
    for (int b = 0; b < 80; ++b) script += "c = audio.add(t1, '" + path + "', at=" + std::to_string (2 + b / 4) + "." + std::to_string (1 + b % 4) + ", len=1, tempo=120); c.offset = 1\n";
    run (script);

    const auto file = folder.getChildFile ("Song.song");
    REQUIRE (projectfile::save (session.project(), file));
    const auto opened = projectfile::open (*engine, file);
    REQUIRE (opened);

    double most = 0;
    const auto before = clips::all (session.project()), after = clips::all (**opened);
    REQUIRE (after.size() == 80);
    for (std::size_t i = 0; i < after.size(); ++i) most = std::max (most, std::abs (audioclips::readingOf (*after[i].audio).offset - audioclips::readingOf (*before[i].audio).offset));
    INFO (most * 1000.0 << " ms");
    CHECK (most < 1.0e-5);
}

TEST_CASE_METHOD (Fixture, "a loop has to be in the file", "[clips]")
{
    run ("t = track.add('Clicks'); c = audio.add(t, '" + clicks ({ 1 }, 2.0) + "', at=1, tempo=120, len=4bar)");
    CHECK (contains (errorFrom ("c1.loopFrom = 5"), "the file is only 2s long"));
    CHECK (contains (errorFrom ("c1.loopTo = 5"), "the file is only 2s long"));
    CHECK (contains (errorFrom ("c1.loopFrom = 1.9999"), "nothing to loop"));
    CHECK (contains (errorFrom ("c1.loopFrom = 1; c1.loopTo = 1.001"), "nothing to loop"));
    run ("c1.loopTo = 0.5; c1.loopFrom = 1; c1.loopTo = 1.5");          // in any order
    CHECK (get ("c1.loopFrom") == "c1.loopFrom=1s");

    // Another file, too short for the part.
    const auto shorter = folder.getChildFile ("short.wav");
    test::writeConstant (shorter, 0.5f, 22050);
    run ("c1.file = '" + shorter.getFullPathName().toStdString() + "'");
    CHECK (std::isfinite (audioclips::readingOf (*clips::find (session.project(), 1).audio).offset));
    CHECK (renderAudio (session.project()).getMagnitude (0, 44100) > 0.4f);
}
