#include "commands/SessionFixture.h"
#include "engine/MixAnalysis.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct Fixture : test::SessionFixture
{
    MixReport measure (std::set<int> among = {})        { return measureWith ({ std::move (among), {}, {} }); }

    MixReport measureWith (MixAnalysis::Options options)
    {
        const auto bar = session.project().ticksPerBar();
        auto analysis = MixAnalysis::create (session.project(), { bar, 5 * bar }, std::move (options));
        if (! analysis) FAIL (analysis.error().message);
        auto report = (*analysis)->runNow();
        if (! report) FAIL (report.error().message);
        return *report;
    }

    static const MixReport::Track& track (const MixReport& r, int number)
    {
        for (auto& t : r.tracks) if (t.number == number) return t;
        FAIL ("track " << number << " isn't in the report");
        return r.tracks.front();
    }
};
}

TEST_CASE_METHOD (Fixture, "one render measures the mix and every track after the faders", "[analysis]")
{
    run ("a = track.add('Bass'); device.add(a, 'bass808'); clip.add(a, at=1, len=8bar, notes='A1@1:4')\n"
         "b = track.add('Bass 2'); device.add(b, 'bass808'); clip.add(b, at=1, len=8bar, notes='A1@1:4')\n"
         "c = track.add('Silent')\n"
         "g = track.group('Low', [b])");

    const auto before = measure();
    REQUIRE (before.tracks.size() == 2);
    CHECK (before.tracks[0].share == Approx (0.5f).margin (0.02));
    CHECK (before.covers.empty());                      // equally loud, so neither covers the other
    CHECK (before.bands[0] + before.bands[1] > before.bands[4] + before.bands[5]);
    CHECK (before.correlation == Approx (1.0f).margin (0.01));

    // Two equal sounds add up to 6 dB more than one.
    CHECK (before.loudness == Approx (track (before, 1).loudness + 6.0f).margin (0.3));

    const auto revision = session.revision();
    run ("t4.vol = -12dB");
    const auto after = measure();
    CHECK (track (after, 2).loudness == Approx (track (before, 2).loudness - 12.0f).margin (0.2));
    CHECK (track (after, 1).loudness == Approx (track (before, 1).loudness).margin (0.1));
    REQUIRE (after.covers.size() == 1);
    CHECK (after.covers[0].by == 1);
    CHECK (after.covers[0].covered == 2);
    CHECK (after.covers[0].share > 0.5f);
    CHECK (measure ({ 1 }).covers.empty());
    CHECK (session.revision() == revision + 1);         // measuring changes nothing

    CHECK (session.project().devicesOn ({ Kind::track, 1 }).size() == 1);
}

TEST_CASE_METHOD (Fixture, "the strips of the mixer are measured with groups, master and what turns down", "[analysis][mixer]")
{
    run ("a = track.add('Bass'); device.add(a, 'bass808'); clip.add(a, at=1, len=8bar, notes='A1@1:4')\n"
         "g = track.group('Low', [a]); c = device.add(g, 'compressor'); c.threshold = -40dB; c.ratio = 4:1\n"
         "g.vol = -6dB; device.add(master, 'limiter')\n"
         "s = track.add('Silent')");

    const auto r = measure();
    REQUIRE (r.strips.size() == 3);
    CHECK (r.strips[0].name == "Low");
    CHECK (r.strips[0].fader == Approx (-6.0f).margin (0.01));
    CHECK (r.strips[1].name == "Bass");
    CHECK (r.strips[2].channel.kind == Kind::master);
    CHECK (r.strips[2].truePeak == r.truePeak);
    CHECK (r.strips[0].truePeak < r.strips[1].truePeak - 5.0f);         // turned down, then by its fader
    REQUIRE (r.reductions.size() == 1);                                 // the limiter had nothing to do
    CHECK (r.reductions[0].channel == r.strips[0].channel);
    CHECK (r.reductions[0].most > 5.0f);
}

TEST_CASE_METHOD (Fixture, "parts of a song are measured by themselves", "[analysis]")
{
    run ("a = track.add('Bass'); device.add(a, 'bass808'); clip.add(a, at=1, len=3bar, notes='A1@1:4')\n"
         "b = track.add('Late'); device.add(b, 'bass808'); clip.add(b, at=3, len=1bar, notes='A2@1:4')");
    const auto bar = session.project().ticksPerBar();
    const auto report = measureWith ({ {}, { bar, 2 * bar, 3 * bar, 4 * bar }, {} });      // bars 2, 3, 4 and 5
    REQUIRE (report.parts.size() == 4);
    REQUIRE (report.parts[0].tracks.size() == 1);
    CHECK (report.parts[0].tracks[0].first == 1);
    CHECK (report.parts[0].tracks[0].second == Approx (report.parts[0].mix.loudness).margin (0.3));
    CHECK (report.parts[1].tracks.size() == 2);
    CHECK (report.parts[1].mix.loudness > report.parts[0].mix.loudness + 1.0f);
    CHECK (report.parts[3].mix.loudness < report.parts[0].mix.loudness - 10.0f);           // only what rings on
}

TEST_CASE_METHOD (Fixture, "a report says what is lost in mono and on small speakers", "[analysis]")
{
    run ("a = track.add('Bass'); device.add(a, 'bass808'); clip.add(a, at=1, len=8bar, notes='A1@1:4')\n"
         "b = track.add('Wide'); device.add(b, 'wavetable'); u = device.add(b, 'utility'); clip.add(b, at=1, len=8bar, notes='C5@1:4')\n"
         "u.invertRight = on");
    const auto report = measure();
    CHECK (track (report, 1).sound.lostInMono < 0.1f);
    CHECK (track (report, 1).sound.lostOnPhone > 10.0f);
    CHECK (track (report, 2).sound.lostInMono > 10.0f);
    CHECK (track (report, 2).sound.lostOnPhone < 1.0f);
}

TEST_CASE_METHOD (Fixture, "a mix is held against the loudest stretch of another recording", "[analysis]")
{
    run ("a = track.add('Bass'); device.add(a, 'bass808'); clip.add(a, at=1, len=8bar, notes='A1@1:4')");

    // Noise that is louder from 20 to 40 seconds.
    const juce::TemporaryFile other (".wav");
    {
        juce::AudioBuffer<float> noise (2, 44100 * 60);
        juce::Random random (1);
        for (int n = 0; n < noise.getNumSamples(); ++n)
            for (int channel = 0; channel < 2; ++channel) noise.setSample (channel, n, (random.nextFloat() - 0.5f) * (n / 44100 >= 20 && n / 44100 < 40 ? 0.5f : 0.05f));
        const std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (other.getFile().createOutputStream().release(), 44100, 2, 16, {}, 0));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (noise, 0, noise.getNumSamples()));
    }

    const auto found = measureWith ({ {}, {}, MixAnalysis::Reference { other.getFile(), {} } });
    REQUIRE (found.reference);
    CHECK (found.reference->start >= 19.6);
    CHECK (found.reference->end <= 40.4);
    CHECK (found.reference->sound.sideShare == Approx (0.5f).margin (0.02));
    CHECK (found.bands[0] > found.reference->sound.bands[0] + 10.0f);
    CHECK (found.bands[6] < found.reference->sound.bands[6] - 10.0f);

    const auto chosen = measureWith ({ {}, {}, MixAnalysis::Reference { other.getFile(), 5.0 } });
    REQUIRE (chosen.reference);
    CHECK (chosen.reference->start == Approx (5.0));
    CHECK (chosen.reference->sound.loudness == Approx (found.reference->sound.loudness - 20.0f).margin (0.5));
}

TEST_CASE_METHOD (Fixture, "tracks that cancel each other in the low end are found, and a delay brings them together", "[analysis]")
{
    run ("song.tempo = 120\n"
         "a = track.add('Kick'); device.add(a, 'bass808'); clip.add(a, at=1, len=8bar, loop=1bar, notes='G1@1:.5 G1@3:.5')\n"
         "b = track.copy(a); b.name = 'Bass'; c = track.add('Hat'); device.add(c, 'drum')");
    CHECK (measure().lowClashes.empty());

    // Half a wave of G1, which is 49 Hz.
    run ("t2.delay = 10ms");
    CHECK (get ("t2.delay") == "t2.delay=10ms");
    const auto apart = measure();
    REQUIRE (apart.lowClashes.size() == 1);
    const auto clash = apart.lowClashes.front();
    CHECK (clash.first == 1);
    CHECK (clash.second == 2);
    CHECK (clash.now < -3);
    CHECK (clash.best > 1);

    const auto quiet = apart.loudness;
    run ("t2.delay = " + std::to_string ((int) std::lround (10 + clash.delay)) + "ms");
    CHECK (measure().lowClashes.empty());
    CHECK (measure().loudness > quiet + 3);

    // Earlier than the others means that the others wait.
    run ("t2.delay = 0ms; t1.delay = -10ms");
    CHECK (measure().lowClashes.size() == 1);
}
