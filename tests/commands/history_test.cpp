#include "SessionFixture.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::commands;
using daw::test::SessionFixture;

TEST_CASE ("the log keeps who did what, when and with which script", "[history]")
{
    HistoryLog log;
    Step step { 3, "claude", "Hat \"rolls\"", {}, "## Hats\nt1.vol = -3dB\n\nt1.pan = 10" };
    for (int i = 0; i < 40; ++i) step.changes.push_back ({ Change::Type::changed, { Kind::track, 1 }, "vol", "0dB", "-3dB" });
    log.add (step);
    log.add ({ 4, "user", "Undo", {} });
    log.setUndone (3, true);

    // Through text, as in a file.
    const auto xml = log.toState().toXmlString();
    const auto read = HistoryLog::fromState (juce::ValueTree::fromXml (xml));
    REQUIRE (read.entries().size() == 2);
    const auto* entry = read.find (1);
    REQUIRE (entry != nullptr);
    CHECK (entry->author == "claude");
    CHECK (entry->label == step.label);
    CHECK (entry->script == step.script);
    CHECK (entry->changes.size() == 30);
    CHECK (entry->moreChanges == 10);
    CHECK (entry->isUndone);
    CHECK (entry->time.toMilliseconds() == step.time.toMilliseconds());
    CHECK (entry->revision == 0);           // revisions start again when a project is opened
    CHECK (read.find (3) == nullptr);
}

TEST_CASE ("the log forgets the oldest steps and doesn't reuse their numbers", "[history]")
{
    HistoryLog log;
    for (int i = 1; i <= HistoryLog::maxEntries + 5; ++i) log.add ({ i, "user", "Step", {} });
    CHECK (log.entries().size() == (std::size_t) HistoryLog::maxEntries);
    CHECK (log.find (5) == nullptr);
    REQUIRE (log.find (6) != nullptr);
    CHECK (log.find (6)->revision == 6);
}

TEST_CASE_METHOD (SessionFixture, "agents can read the history", "[history]")
{
    REQUIRE (session.run ("k = track.add('Kick')\nk.vol = -4dB", { "Add a kick", "claude" }));
    REQUIRE (session.run ("t1.vol = -9dB", { "Too loud" }));
    REQUIRE (session.undo());

    const auto all = read (session, "history");
    REQUIRE (all);
    CHECK (all->find ("claude \"Add a kick\": + t1") != std::string::npos);
    CHECK (all->find ("user \"Too loud\" (undone)") != std::string::npos);
    CHECK (all->find ("h3 ") != std::string::npos);

    const auto last = read (session, "history(1)");
    REQUIRE (last);
    CHECK (last->find ("h2 ") == std::string::npos);

    const auto theirs = read (session, "history('claude')");
    REQUIRE (theirs);
    CHECK (theirs->find ("Too loud") == std::string::npos);

    const auto one = read (session, "history(h1)");
    REQUIRE (one);
    CHECK (one->find ("script:\nk = track.add('Kick')\nk.vol = -4dB") != std::string::npos);
    CHECK_FALSE (read (session, "history(h99)"));
    CHECK_FALSE (read (session, "history(hx)")->empty());
}

TEST_CASE_METHOD (SessionFixture, "the history is saved with the project and goes on when it is opened", "[history]")
{
    REQUIRE (session.run ("track.add('Kick')", { "Add a kick", "claude" }));
    const juce::TemporaryFile file (projectfile::extension);
    auto snapshot = projectfile::capture (session.project());
    snapshot.history = session.log().toState();
    REQUIRE (projectfile::write (snapshot, file.getFile()));

    juce::ValueTree history;
    auto opened = projectfile::open (session.project().edit().engine, file.getFile(), &history);
    REQUIRE (opened);
    CHECK_FALSE ((*opened)->edit().state.getChildWithName ("HISTORY").isValid());

    Session next (std::move (*opened));
    next.continueLog (HistoryLog::fromState (history));
    REQUIRE (next.run ("t1.vol = -3dB", {}));
    REQUIRE (next.log().entries().size() == 2);
    CHECK (next.log().find (1)->author == "claude");
    CHECK (next.log().find (2)->revision == next.revision());
}
