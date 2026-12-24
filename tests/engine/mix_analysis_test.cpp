#include "commands/SessionFixture.h"
#include "engine/MixAnalysis.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct Fixture : test::SessionFixture
{
    MixReport measure (std::set<int> among = {})
    {
        const auto bar = session.project().ticksPerBar();
        auto analysis = MixAnalysis::create (session.project(), { bar, 5 * bar }, std::move (among));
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
