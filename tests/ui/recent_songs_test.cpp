#include "app/RecentSongs.h"
#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using app::RecentSongs;

namespace
{
juce::File at (const juce::String& path)        { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-recent").getChildFile (path + ".song"); }

juce::StringArray namesIn (RecentSongs& recent)
{
    juce::StringArray names;
    for (auto& song : recent.songs()) names.add (song.folder.isEmpty() ? song.name : song.name + " in " + song.folder);
    return names;
}

struct Rows
{
    explicit Rows (const juce::PopupMenu& menu)
    {
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) if (! i.getItem().isSeparator) all.push_back (i.getItem());
    }

    std::vector<juce::PopupMenu::Item> all;
};
}

TEST_CASE ("the last ten songs are kept, newest first and each once", "[recent]")
{
    RecentSongs recent;
    recent.exists = [] (auto&) { return true; };
    juce::String saved;
    recent.onChanged = [&] (const juce::String& text) { saved = text; };

    for (int i = 1; i <= 12; ++i) recent.add (at ("Song " + juce::String (i)));
    recent.add (at ("Song 5"));

    RecentSongs next;
    next.exists = recent.exists;
    next.fromText (saved);
    CHECK (namesIn (next) == juce::StringArray { "Song 5", "Song 12", "Song 11", "Song 10", "Song 9", "Song 8", "Song 7", "Song 6", "Song 4", "Song 3" });
}

TEST_CASE ("songs with the same name show as much of their folder as tells them apart", "[recent]")
{
    RecentSongs recent;
    recent.exists = [] (auto&) { return true; };
    for (auto* path : { "Summer/One/Beat", "Winter/One/Beat", "Album/Beat", "Album/Other" }) recent.add (at (path));

    const auto slash = juce::File::getSeparatorString();
    CHECK (namesIn (recent) == juce::StringArray { "Other", "Beat in Album", "Beat in Winter" + slash + "One", "Beat in Summer" + slash + "One" });
}

TEST_CASE ("a song that is gone is left out of the menu, and is back when its file is", "[recent]")
{
    const auto kept = at ("Kept"), gone = at ("Gone");
    REQUIRE (kept.create());
    REQUIRE (gone.create());
    RecentSongs recent;
    recent.add (kept);
    recent.add (gone);
    CHECK (namesIn (recent) == juce::StringArray { "Gone", "Kept" });

    gone.deleteFile();
    CHECK (namesIn (recent) == juce::StringArray { "Kept" });
    REQUIRE (gone.create());
    CHECK (namesIn (recent) == juce::StringArray { "Gone", "Kept" });
    kept.getParentDirectory().deleteRecursively();
}

TEST_CASE ("a drive that doesn't answer holds up neither the menu nor the other songs", "[recent]")
{
    const auto drive = std::make_shared<juce::WaitableEvent> (true);
    const auto questions = std::make_shared<std::atomic<int>> (0);
    RecentSongs recent;
    recent.exists = [drive, questions] (const juce::File& file)
    {
        if (file.getFileName() != "Away.song") return true;
        ++*questions;
        drive->wait();
        return true;
    };
    recent.add (at ("Here"));
    recent.add (at ("Away"));

    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 5; ++i)
    {
        const Rows rows (recent.menu ([] (juce::File) {}));
        REQUIRE (rows.all.size() == 3);
        CHECK (rows.all[0].text == "Away");
        CHECK_FALSE (rows.all[0].isEnabled);
        CHECK (rows.all[1].isEnabled);
    }

    CHECK (juce::Time::getMillisecondCounterHiRes() - start < 1000.0);
    CHECK (*questions == 1);

    drive->signal();
    for (int i = 0; i < 100 && ! recent.songs().front().isReachable; ++i) juce::Thread::sleep (10);
    CHECK (recent.songs().front().isReachable);
}

TEST_CASE_METHOD (test::UiFixture, "Open recent is in the File menu, right after Open", "[ui][menus][recent]")
{
    RecentSongs recent;
    recent.exists = [] (auto&) { return true; };
    juce::File opened;
    ui::MainView::Host host;
    host.recentSongs = [&] { return recent.menu ([&] (juce::File song) { opened = song; }); };
    view.reset();
    view = std::make_unique<ui::MainView> (session, transport, std::move (host));

    const auto row = [&]
    {
        const Rows rows (view->menuModel().getMenuForIndex (0, "File"));
        const auto open = std::ranges::find (rows.all, juce::String ("Open..."), &juce::PopupMenu::Item::text);
        REQUIRE (rows.all.end() - open > 1);
        CHECK (open[1].text == "Open recent");
        return open[1];
    };

    CHECK_FALSE (row().isEnabled);          // nothing to open yet
    recent.add (at ("Beat"));
    REQUIRE (row().isEnabled);

    const Rows songs (*row().subMenu);
    REQUIRE (songs.all.size() == 2);
    songs.all[0].action();
    CHECK (opened == at ("Beat"));
    CHECK (songs.all[1].text == "Clear list");
    songs.all[1].action();
    CHECK_FALSE (row().isEnabled);
}
