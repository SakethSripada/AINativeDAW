#include "EngineFixture.h"
#include "commands/TrackSound.h"
#include "engine/MixAnalysis.h"
#include "commands/Templates.h"
#include "library/TemplateScripts.h"
#include "model/Clips.h"
#include "model/Sections.h"
#include "model/SongTime.h"

/** The first thing that many people will hear. */
using namespace daw;
using daw::test::EngineFixture;

namespace
{
struct Demo : EngineFixture
{
    std::unique_ptr<Project> song = []
    (te::Engine& e) { auto made = Templates::createDemo (e); if (! made) FAIL (made.error().message); return std::move (*made); } (*engine);

    MixReport measured (int from, int to)       // whole bars, the last one not included
    {
        const auto bars = song->bars();
        auto analysis = MixAnalysis::create (*song, { bars.startOf (from), bars.startOf (to) });
        if (! analysis) FAIL (analysis.error().message);
        auto report = (*analysis)->runNow();
        if (! report) FAIL (report.error().message);
        return *report;
    }
};
}

TEST_CASE_METHOD (Demo, "the demo song is a whole one, made only with what the application brings", "[demo]")
{
    notation::Ticks end = 0;
    for (auto& c : clips::all (*song)) end = std::max (end, c.end());
    const double seconds = (double) end / (double) notation::ticksPerBeat * 60.0 / 116.0;
    CHECK ((seconds >= 90 && seconds <= 120));
    CHECK (sections::all (*song).size() >= 6);

    int playing = 0, returns = 0;
    for (auto* track : song->tracks())
    {
        const auto kind = commands::kindOf (*song, *track);
        CHECK (kind != commands::TrackKind::audio);
        returns += kind == commands::TrackKind::returns;
        if (const auto sound = commands::soundOf (*song, *track))
        {
            INFO (sound->id);
            ++playing;
            CHECK_FALSE (sound->id.starts_with ("instrument"));           // needs a sound pack
        }
    }

    CHECK (playing >= 10);
    CHECK (returns >= 3);
    CHECK (library::templateScripts().back().name != library::demoSong().name);
}

TEST_CASE_METHOD (Demo, "the demo song rises and falls, and its master is level and never too loud", "[demo]")
{
    std::map<std::string, MixReport> parts;
    for (auto& s : sections::all (*song)) parts[s.name] = measured ((int) song->bars().toPosition (s.start).bar, (int) song->bars().toPosition (s.end).bar);
    const auto loudness = [&] (const char* name) { INFO (name); REQUIRE (parts.contains (name)); return parts.at (name).loudness; };

    CHECK (loudness ("Verse") > loudness ("Intro") + 3);
    CHECK (loudness ("Chorus") > loudness ("Verse") + 2);
    CHECK (loudness ("Break") < loudness ("Chorus") - 2);
    CHECK (loudness ("Last chorus") >= loudness ("Chorus"));
    CHECK (loudness ("Outro") < loudness ("Break"));

    for (auto& [name, part] : parts) { INFO (name); CHECK (part.truePeak < -0.8f); CHECK (part.lowCorrelation > 0.85f); }

    const auto whole = measured (1, 57);
    CHECK ((whole.loudness > -15.0f && whole.loudness < -12.5f));
    CHECK (whole.crest > 10);

    for (auto* name : { "Chorus", "Last chorus" })
    {
        INFO (name);
        for (float band : parts.at (name).bands) CHECK (std::abs (band) < 9.0f);
        CHECK (parts.at (name).sideShare > 0.08f);
        CHECK (parts.at (name).tracks.size() >= 10);
    }
}
