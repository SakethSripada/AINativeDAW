#include "EngineFixture.h"
#include "commands/Session.h"
#include "engine/Backups.h"
#include "engine/Recovery.h"

using namespace daw;

namespace
{
struct Folder
{
    juce::File path = juce::File::createTempFile ("recovery");
    Folder()    { path.createDirectory(); }
    ~Folder()   { path.deleteRecursively(); }
};

struct Fixture : test::EngineFixture
{
    Folder folder;
    commands::Session session { newProject() };

    Recovery::Copy makeCopy (const juce::String& name, const juce::File& original = {})
    {
        FileWorker files;
        Recovery recovery (folder.path, files);
        auto copy = recovery.newCopy();
        copy.name = name;
        copy.original = original;
        recovery.write (copy, projectfile::capture (session.project()), {});
        return copy;
    }
};

juce::Time at (int day, int hour, int minute = 0)      { return { 2026, 11, day, hour, minute }; }
}

TEST_CASE_METHOD (Fixture, "work left behind is offered, taken and removed", "[recovery]")
{
    REQUIRE (session.run ("song.tempo = 133; track.add('Kick')", {}));
    const auto original = folder.path.getChildFile ("elsewhere/Night bus.song");
    const auto left = makeCopy ("Night bus", original);

    FileWorker files;
    Recovery next (folder.path, files);
    const auto offered = next.leftBehind();
    REQUIRE (offered.size() == 1);
    CHECK (offered.front().name == "Night bus");
    CHECK (offered.front().original == original);
    CHECK (offered.front().file == left.file);

    const auto taken = next.take (offered.front());
    REQUIRE (taken);
    CHECK (next.leftBehind().empty());
    const auto project = projectfile::open (*engine, taken->file);
    REQUIRE (project);
    CHECK ((*project)->edit().tempoSequence.getTempo (0)->getBpm() == 133.0);

    next.remove (*taken);
    while (files.isBusy()) juce::Thread::sleep (1);
    CHECK (taken->file.getParentDirectory().getNumberOfChildFiles (juce::File::findFiles) == 0);
}

TEST_CASE_METHOD (Fixture, "a program's own copies aren't offered to it", "[recovery]")
{
    FileWorker files;
    Recovery recovery (folder.path, files);
    recovery.write (recovery.newCopy(), projectfile::capture (session.project()), {});
    while (files.isBusy()) juce::Thread::sleep (1);
    CHECK (recovery.leftBehind().empty());
}

TEST_CASE_METHOD (Fixture, "copies nobody wanted go after a month", "[recovery]")
{
    makeCopy ("Recent");
    makeCopy ("Old").file.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (31));

    FileWorker files;
    const Recovery recovery (folder.path, files);
    REQUIRE (recovery.leftBehind().size() == 1);
    CHECK (recovery.leftBehind().front().name == "Recent");
}

TEST_CASE_METHOD (Fixture, "a copy finds the samples beside the original", "[recovery]")
{
    const auto song = folder.path.getChildFile ("song");
    const auto sample = song.getChildFile ("kick.wav");
    song.createDirectory();
    test::writeConstant (sample, 0.5f, 100);
    REQUIRE (session.run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.sample = '" + sample.getFullPathName().toStdString() + "'", {}));
    const auto file = song.getChildFile ("Beat.song");
    REQUIRE (projectfile::save (session.project(), file));

    const auto copy = makeCopy ("Beat", file);
    const auto recovered = projectfile::open (*engine, copy.file);
    REQUIRE (recovered);
    CHECK (projectfile::missingFiles (**recovered).empty());

    // A backup lives a folder further down than the project whose paths it holds.
    REQUIRE (backups::keep (file));
    const auto kept = backups::of (file);
    REQUIRE (kept.size() == 1);
    CHECK (backups::projectOf (kept.front()) == file);
    const auto old = projectfile::open (*engine, kept.front());
    REQUIRE (old);
    CHECK (projectfile::missingFiles (**old).empty());
}

TEST_CASE ("backups thin out with age", "[recovery]")
{
    const std::vector times { at (23, 14, 30), at (23, 14, 20), at (23, 14, 10), at (23, 14), at (23, 13), at (23, 12),
                              at (22, 20), at (22, 10), at (20, 9), at (12, 9), at (11, 9), at (10, 9), at (9, 9) };
    CHECK (backups::worthKeeping (times) == std::vector { true, true, true, true, true, false, true, false, true, true, true, true, false });
}

TEST_CASE ("only files that were kept as backups count as backups", "[recovery]")
{
    const juce::File folder ("/music/Beat");
    CHECK (backups::isBackup (folder.getChildFile ("Backups/Beat 2 2026-12-23 14-05-09.song")));
    CHECK (backups::projectOf (folder.getChildFile ("Backups/Beat 2 2026-12-23 14-05-09.song")) == folder.getChildFile ("Beat 2.song"));
    CHECK_FALSE (backups::isBackup (folder.getChildFile ("Backups/Beat 2.song")));
    CHECK_FALSE (backups::isBackup (folder.getChildFile ("Backups/2026-12-23 14-05-09.song")));
    CHECK_FALSE (backups::isBackup (folder.getChildFile ("Backups/Beat 2026-13-23 14-05-09.song")));
    CHECK_FALSE (backups::isBackup (folder.getChildFile ("Beat 2026-12-23 14-05-09.song")));
}
