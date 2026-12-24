#include "ui/support/LastFolders.h"
#include <catch2/catch_test_macros.hpp>

using daw::ui::LastFolders;
using Kind = LastFolders::Kind;

TEST_CASE ("songs, exports and samples each begin in the folder that was used last", "[folders]")
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-folders");
    const auto songs = root.getChildFile ("My songs"), samples = root.getChildFile ("Samples"), beside = root.getChildFile ("Beside the song");
    for (auto& folder : { songs, samples, beside }) REQUIRE (folder.createDirectory());

    LastFolders folders;
    juce::String saved;
    folders.onChanged = [&] (const juce::String& text) { saved = text; };

    // Before anything was chosen there is always a folder, never the one that the program was started in.
    for (auto kind : { Kind::songs, Kind::exports, Kind::samples })
    {
        CHECK (folders.of (kind).isDirectory());
        CHECK (folders.of (kind) != juce::File::getCurrentWorkingDirectory());
    }

    CHECK (folders.of (Kind::exports, beside) == beside);

    folders.set (Kind::songs, songs);
    folders.set (Kind::samples, samples);
    LastFolders next;
    next.fromText (saved);
    CHECK (next.of (Kind::songs) == songs);
    CHECK (next.of (Kind::samples) == samples);
    CHECK (next.of (Kind::exports, beside) == beside);

    next.set (Kind::exports, songs);
    CHECK (next.of (Kind::exports, beside) == songs);

    // A folder that is gone isn't offered.
    songs.deleteRecursively();
    CHECK (next.of (Kind::songs) != songs);
    CHECK (next.of (Kind::exports, beside) == beside);
    root.deleteRecursively();
}
