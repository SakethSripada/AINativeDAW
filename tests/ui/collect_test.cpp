#include "../commands/SessionFixture.h"
#include "app/CollectFiles.h"
#include "engine/ProjectFile.h"
#include "model/AudioClips.h"

using namespace daw;

TEST_CASE_METHOD (test::SessionFixture, "audio from elsewhere is copied into the project's folder only when asked", "[ui][collect]")
{
    const auto root = juce::File::createTempFile ("collect"), library = root.getChildFile ("library"), other = root.getChildFile ("other"), song = root.getChildFile ("song");
    for (auto& f : { library, other, song }) REQUIRE (f.createDirectory());
    test::writeConstant (library.getChildFile ("hit.wav"), 0.5f, 4410);
    test::writeConstant (other.getChildFile ("hit.wav"), 0.25f, 4410);
    const auto path = [] (const juce::File& f) { return f.getFullPathName().toStdString(); };

    run ("t = track.add('Loop'); s = device.add(t, 'sampler'); s.sample = '" + path (library.getChildFile ("hit.wav")) + "'; audio.add(t, '" + path (other.getChildFile ("hit.wav"))
         + "', at=1); audio.add(t, '" + path (library.getChildFile ("hit.wav")) + "', at=2)");
    REQUIRE (projectfile::save (session.project(), song.getChildFile ("Song.song")));
    CHECK (song.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);

    const auto outside = app::filesOutside (session.project(), song);
    REQUIRE (outside.size() == 2);
    const auto copies = app::copyFiles (outside, song.getChildFile ("Samples"));
    REQUIRE (copies);
    CHECK (song.getChildFile ("Samples").getNumberOfChildFiles (juce::File::findFiles) == 2);       // both, though they have one name

    const int revision = session.revision();
    run (commands::scriptToReplace (session.project(), *copies));
    CHECK (session.revision() == revision + 1);
    CHECK (app::filesOutside (session.project(), song).empty());
    for (auto* clip : audioclips::all (session.project())) CHECK (audioclips::fileOf (*clip).isAChildOf (song));

    // Again, and there is nothing new to copy.
    REQUIRE (app::copyFiles (outside, song.getChildFile ("Samples")));
    CHECK (song.getChildFile ("Samples").getNumberOfChildFiles (juce::File::findFiles) == 2);
    REQUIRE (session.undo());
    CHECK (app::filesOutside (session.project(), song).size() == 2);

    // Moved somewhere else, they are found by name, and the old folders tell two of one name apart.
    const auto moved = root.getChildFile ("moved");
    REQUIRE (moved.createDirectory());
    REQUIRE (library.moveFileTo (moved.getChildFile ("library")));
    REQUIRE (other.moveFileTo (moved.getChildFile ("other")));
    REQUIRE (projectfile::missingFiles (session.project()).size() == 2);
    const auto found = app::findFiles (projectfile::missingFiles (session.project()), root);
    REQUIRE (found.size() == 2);
    for (auto& r : found) CHECK (r.to.getParentDirectory().getFileName() == r.from.getParentDirectory().getFileName());
    run (commands::scriptToReplace (session.project(), found));
    CHECK (projectfile::missingFiles (session.project()).empty());
    root.deleteRecursively();
}
