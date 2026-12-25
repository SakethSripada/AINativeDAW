#include "EngineFixture.h"
#include "commands/TrackSound.h"
#include "engine/MixAnalysis.h"
#include "commands/Templates.h"
#include "library/TemplateScripts.h"
#include "model/Clips.h"
#include <set>

/** Projects to start from: whether they are mixed, and whether one's own come back as they were saved. */
using namespace daw;
using daw::test::EngineFixture;

namespace
{
struct Folder
{
    juce::File file = juce::File::createTempFile ("templates");
    ~Folder()                               { file.deleteRecursively(); }
};

std::unique_ptr<Project> created (te::Engine& engine, const juce::String& name)
{
    auto project = Templates (juce::File()).create (engine, name);
    if (! project) FAIL (name << ": " << project.error().message);
    return std::move (*project);
}
}

TEST_CASE_METHOD (EngineFixture, "in every template each track sounds within two bars, and the mix is level", "[templates]")
{
    REQUIRE (library::templateScripts().size() >= 8);

    for (auto& t : library::templateScripts())
    {
        INFO (t.name);
        CHECK (t.description.size() > 20);
        const auto project = created (*engine, t.name);

        std::set<int> withClips;
        for (auto& c : clips::all (*project)) for (auto* track : project->tracks()) if (c.notes.pattern.isValid() && ! Project::isGroup (*track) && commands::soundOf (*project, *track)) withClips.insert (Project::numberOf (track->state));
        if (t.name == "Empty with Groups") { CHECK (clips::all (*project).empty()); continue; }

        const auto measured = [&] (int from, int to)
        {
            const auto bars = project->bars();
            auto analysis = MixAnalysis::create (*project, { bars.startOf (from), bars.startOf (to) });
            if (! analysis) FAIL (analysis.error().message);
            auto report = (*analysis)->runNow();
            if (! report) FAIL (report.error().message);
            return *report;
        };

        std::set<int> heard;
        for (auto& track : measured (1, 3).tracks) if (track.loudness > -50) heard.insert (track.number);
        for (int number : withClips) { INFO (project->nameOf ({ Kind::track, number })); CHECK (heard.contains (number)); }

        const auto mix = measured (1, 9);
        CHECK (mix.truePeak < -0.5f);
        const bool isGuide = t.name == "Record a Voice";                // which leaves room for the voice
        CHECK ((mix.loudness > (isGuide ? -26.0f : -15.0f) && mix.loudness < (isGuide ? -16.0f : -12.0f)));
        CHECK (mix.lowCorrelation > 0.9f);
        if (! isGuide) CHECK ((mix.sideShare > 0.03f && mix.sideShare < 0.3f));

        // Lows carry the weight, and nothing sticks out.
        CHECK (mix.bands[5] > -16.0f);
        for (float band : mix.bands) CHECK (band < 8.0f);
        for (auto& track : mix.tracks) CHECK (track.share < 0.6f);
    }
}

TEST_CASE_METHOD (EngineFixture, "every template has its groups, returns and a ceiling on the master", "[templates]")
{
    for (auto& t : library::templateScripts())
    {
        INFO (t.name);
        const auto project = created (*engine, t.name);
        int groups = 0, returns = 0;
        for (auto* track : project->tracks())
        {
            const auto kind = commands::kindOf (*project, *track);
            groups += Project::isGroup (*track);
            returns += kind == commands::TrackKind::returns;
        }
        CHECK (groups >= 1);
        CHECK (returns >= 2);
        CHECK (project->devicesOn ({ Kind::master }).back()->getName() == "Limiter");
        CHECK_FALSE (project->undo().canUndo());
    }
}

TEST_CASE_METHOD (EngineFixture, "one's own templates are kept, listed, and never replace one by accident", "[templates]")
{
    const Folder folder;
    REQUIRE (folder.file.deleteFile());
    const Templates templates (folder.file);
    CHECK (templates.names()[1].isEmpty());
    CHECK (templates.names()[0].contains ("Trap"));

    const auto project = created (*engine, "Lo-fi");
    const auto snapshot = projectfile::capture (*project);
    REQUIRE (templates.save (snapshot, "My start", false));
    CHECK (templates.names()[1] == juce::StringArray ("My start"));
    CHECK (templates.isUsers ("My start"));

    auto again = templates.create (*engine, "My start");
    REQUIRE (again);
    CHECK ((*again)->tracks().size() == project->tracks().size());
    CHECK (clips::all (**again).size() == clips::all (*project).size());

    CHECK_FALSE (templates.save (snapshot, "My start", false));
    CHECK (templates.save (snapshot, "My start", true));
    CHECK_FALSE (templates.save (snapshot, "trap", true));
    CHECK_FALSE (templates.save (snapshot, "a/b", false));
    CHECK_FALSE (templates.save (snapshot, " ", false));
    CHECK_FALSE (templates.save (snapshot, "~sketch", false));
    CHECK_FALSE (templates.save (snapshot, juce::String::repeatedString ("long ", 40) + "name", false));
    CHECK_FALSE (templates.create (*engine, "Nothing"));

    // One from before projects were called .spritz.
    REQUIRE (folder.file.getChildFile ("My start.spritz").moveFileTo (folder.file.getChildFile ("Older.song")));
    CHECK (templates.names()[1] == juce::StringArray ("Older"));
    CHECK (templates.isUsers ("Older"));
    CHECK (templates.create (*engine, "Older"));
}
