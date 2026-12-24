#include "EngineFixture.h"
#include "ai/Proposals.h"

using namespace daw;
using commands::Session;

namespace
{
struct Fixture : test::EngineFixture
{
    Session session { newProject() };
    ai::Proposals proposals { session };

    void run (const std::string& script, const std::string& author = "user")
    {
        const auto outcome = session.run (script, { "Setup", author });
        if (! outcome) FAIL (outcome.error().message);
    }

    int propose (const std::string& script, std::optional<int> base = {})
    {
        const auto p = proposals.create (script, "Idea", "agent", base);
        if (! p) FAIL (p.error().message);
        return p->number;
    }

    static bool contains (const std::string& text, const char* part)     { return text.find (part) != std::string::npos; }
};

struct Counter final : ai::Proposals::Listener
{
    int calls = 0;
    void proposalsChanged() override    { ++calls; }
};
}

TEST_CASE_METHOD (Fixture, "a proposal changes nothing until it is accepted, and then is one undo step", "[proposals]")
{
    Counter counter;
    proposals.addListener (&counter);
    const int number = propose ("k = track.add('Kick'); k.vol = -4dB; clip.add(k, at=1, notes='1 3')");

    CHECK (session.project().tracks().empty());
    CHECK (session.revision() == 0);
    CHECK (proposals.find (number)->changes.size() == 4);
    CHECK (proposals.open().size() == 1);

    const auto outcome = proposals.accept (number);
    REQUIRE (outcome);
    CHECK (session.revision() == 1);
    CHECK (session.stepsSince (0).front().author == "agent");
    CHECK (session.stepsSince (0).front().label == "Idea");
    CHECK (proposals.find (number)->state == ai::Proposal::State::accepted);
    CHECK (counter.calls == 2);

    REQUIRE (session.undo());
    CHECK (session.project().tracks().empty());
    CHECK (contains (proposals.accept (number).error().message, "p1 was already accepted"));
    proposals.removeListener (&counter);
}

TEST_CASE_METHOD (Fixture, "part of a proposal brings the parts it uses", "[proposals]")
{
    const auto script = "## tracks\nk = track.add('Kick')\nh = track.add('Hat')\n"
                        "## kick\nclip.add(k, at=1, notes='1 3')\n"
                        "## bass\nb = track.add('808')\n"
                        "## levels\nb.vol = -4";
    const int number = propose (script);
    CHECK (proposals.find (number)->parts == std::vector<std::string> { "tracks", "kick", "bass", "levels" });
    CHECK (contains (proposals.accept (number, { "hats" }).error().message, "no part called \"hats\""));
    CHECK (proposals.find (number)->state == ai::Proposal::State::open);

    REQUIRE (proposals.accept (number, { "kick" }));
    CHECK (session.project().tracks().size() == 2);
    CHECK (! session.project().find ("808"));

    REQUIRE (proposals.accept (propose (script), { "levels" }));
    CHECK (session.project().find ("808"));
    CHECK (session.project().tracks().size() == 3);
}

TEST_CASE_METHOD (Fixture, "part of a proposal brings the parts whose settings it moves", "[proposals]")
{
    const auto script = "## sound\nk = track.add('Bass')\nf = device.add(k, 'filter')\n"
                        "## movement\nm = mod.add(k, lfo)\nmod.route(m, f.cutoff, 40%)\n"
                        "## build\nautomation.set(f.resonance, '1=0% 5=50%')\n"
                        "## hat\ntrack.add('Hat')";

    for (const auto* part : { "movement", "build" })
    {
        const auto outcome = proposals.accept (propose (script), { part });
        if (! outcome) FAIL (outcome.error().message);
        CHECK (session.project().tracks().size() == 1);
        REQUIRE (session.undo());
    }
}

TEST_CASE_METHOD (Fixture, "a proposal doesn't overwrite what the user did since", "[proposals]")
{
    run ("track.add('Kick'); track.add('Hat')");
    const int conflicting = propose ("t1.vol = -10"), harmless = propose ("t2.vol = -10"), deleting = propose ("track.delete(t1)");
    run ("t1.vol = -3");

    CHECK (contains (proposals.accept (conflicting).error().message, "user changed this in r2"));
    CHECK (contains (proposals.accept (deleting).error().message, "user changed this in r2"));
    CHECK (proposals.accept (harmless));
    REQUIRE (proposals.reject (conflicting));
    CHECK (contains (proposals.reject (conflicting).error().message, "already rejected"));
}

TEST_CASE_METHOD (Fixture, "a proposal that can't work isn't made", "[proposals]")
{
    CHECK (contains (proposals.create ("t9.vol = -3", "Idea", "agent").error().message, "line 1"));
    CHECK (proposals.all().empty());
    CHECK (contains (proposals.accept (1).error().message, "no proposal p1"));

    for (int i = 0; i < ai::Proposals::maxOpen; ++i) propose ("track.add('Kick')");
    CHECK (contains (proposals.create ("track.add('Kick')", "Idea", "agent").error().message, "20 open proposals"));
}

TEST_CASE_METHOD (Fixture, "a base this project never had is refused", "[commands]")
{
    run ("track.add('Kick')");
    CHECK (contains (session.run ("t1.vol = -3", { "Late", "agent", Session::Mode::apply, 7 }).error().message, "r7 isn't a revision"));
}

TEST_CASE_METHOD (Fixture, "a script stops at its time limit and leaves no trace", "[commands]")
{
    Session::ScriptOptions options;
    options.timeLimit = std::chrono::milliseconds (0);
    CHECK (contains (session.run ("track.add('Kick')\ntrack.add('Hat')", options).error().message, "takes too long"));
    CHECK (session.project().tracks().empty());
}

TEST_CASE_METHOD (Fixture, "agents use audio files only in folders the user allowed", "[proposals]")
{
    const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-samples", {});
    const auto allowed = base.getChildFile ("allowed"), other = base.getChildFile ("allowed too");
    REQUIRE (allowed.createDirectory());
    REQUIRE (other.createDirectory());
    test::writeConstant (allowed.getChildFile ("kick.wav"), 0.5f, 100);
    test::writeConstant (other.getChildFile ("secret.wav"), 0.5f, 100);
    run ("k = track.add('Kick'); device.add(k, 'sampler')");

    const auto errorFor = [&] (const juce::String& path)
    {
        const auto outcome = session.run ("d1.sample = '" + path.toStdString() + "'", proposals.optionsFor ("Sample", "agent"));
        return outcome ? std::string() : outcome.error().message;
    };

    const auto kick = allowed.getChildFile ("kick.wav").getFullPathName();
    CHECK (contains (errorFor (kick), "may not use files there"));

    proposals.setSampleFolders ({ allowed });
    CHECK (errorFor (kick) == "");
    CHECK (contains (errorFor (allowed.getChildFile ("none.wav").getFullPathName()), "there is no file"));

    // The same answer whether the file exists or not.
    for (auto path : { other.getChildFile ("secret.wav").getFullPathName(), other.getChildFile ("none.wav").getFullPathName(),
                       allowed.getFullPathName() + "/../allowed too/secret.wav" })
        CHECK (contains (errorFor (path), "may not use files there"));

#ifndef _WIN32
    REQUIRE (other.createSymbolicLink (allowed.getChildFile ("link"), true));
    CHECK (contains (errorFor (allowed.getChildFile ("link/secret.wav").getFullPathName()), "may not use files there"));
#endif

    // The user isn't limited.
    run ("d1.sample = '" + other.getChildFile ("secret.wav").getFullPathName().toStdString() + "'");
    base.deleteRecursively();
}

TEST_CASE_METHOD (Fixture, "changes know their part, and conflicts are told by part until the proposal is renewed", "[proposals]")
{
    run ("k = track.add('Kick'); b = track.add('Bass')");
    const int number = propose ("## Quieter kick\nt1.vol = -3dB\n## Quieter bass\nt2.vol = -6dB");
    const auto& p = *proposals.find (number);
    REQUIRE (p.changes.size() == 2);
    CHECK (p.changes[0].part == "Quieter kick");
    CHECK (p.changes[1].part == "Quieter bass");
    CHECK_FALSE (proposals.conflictIn (p));

    run ("t1.vol = 2dB");
    CHECK (proposals.conflictIn (p, "Quieter kick"));
    CHECK_FALSE (proposals.conflictIn (p, "Quieter bass"));
    CHECK_FALSE (proposals.accept (number));

    REQUIRE (proposals.renew (number));
    CHECK_FALSE (proposals.conflictIn (p));
    CHECK (p.changes[0].before == "2dB");
    REQUIRE (proposals.accept (number));
    CHECK (session.undoableSteps().back().author == "agent");
}
