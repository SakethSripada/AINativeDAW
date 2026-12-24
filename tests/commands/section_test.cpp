#include "SessionFixture.h"

using namespace daw;

namespace
{
struct SectionFixture : test::SessionFixture
{
    /** Four bars of intro with a kick, then four of hook with a kick and a bass. One kick clip spans both. */
    SectionFixture()
    {
        run ("k = track.add('Kick'); b = track.add('Bass'); clip.add(k, at=1, len=8bar, notes='1 3'); clip.add(b, at=5, len=4bar, notes='1:2')\n"
             "i = section.add('Intro', at=1); h = section.add('Hook', at=5)");
    }

    std::vector<std::string> clips()
    {
        juce::StringArray lines;
        lines.addTokens (juce::String (get ("clips()")), "\n", "");
        std::vector<std::string> result;
        for (auto& line : lines) result.push_back (line.fromFirstOccurrenceOf (" ", false, false).toStdString());
        std::sort (result.begin(), result.end());
        return result;
    }

    using Lines = std::vector<std::string>;
};
}

TEST_CASE_METHOD (SectionFixture, "sections are named parts of the song", "[sections]")
{
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..5, s2 \"Hook\" 5..9");
    CHECK (contains (get ("Hook"), "c2 5..9 pat2"));
    CHECK (contains (errorFrom ("section.add('Verse', at=5)"), "'Hook' already starts at 5"));
    run ("s2.name = 'Chorus'; s2.start = 3");
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..3, s2 \"Chorus\" 3..9");
}

TEST_CASE_METHOD (SectionFixture, "copying a section makes room and copies its clips", "[sections]")
{
    const auto before = state();
    run ("c = section.copy(Hook); c.name = 'Hook 2'");
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..5, s2 \"Hook\" 5..9, s3 \"Hook 2\" 9..13");
    CHECK (clips() == Lines { "1..9 pat1", "5..9 pat2", "9..13 pat1", "9..13 pat2" });
    REQUIRE (session.undo());
    CHECK (state() == before);

    // In front of the song, everything else moves back whole.
    run ("section.copy(Hook, to=1, name='Start')");
    CHECK (get ("sections") == "sections: s4 \"Start\" 1..5, s1 \"Intro\" 5..9, s2 \"Hook\" 9..13");
    CHECK (clips() == Lines { "1..5 pat1", "1..5 pat2", "5..13 pat1", "9..13 pat2" });
    CHECK (contains (get ("c1"), "c1 5..13"));
}

TEST_CASE_METHOD (SectionFixture, "moving a section takes its clips along", "[sections]")
{
    run ("section.move(Hook, to=1)");
    CHECK (get ("sections") == "sections: s2 \"Hook\" 1..5, s1 \"Intro\" 5..9");
    CHECK (clips() == Lines { "1..5 pat1", "1..5 pat2", "5..9 pat1" });
    CHECK (contains (get ("c2"), "c2 1..5"));

    run ("section.move(Hook, to=9)");
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..5, s2 \"Hook\" 5..9");
}

TEST_CASE_METHOD (SectionFixture, "time can be inserted and taken out", "[sections]")
{
    run ("time.insert(at=3, len=2bar)");
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..7, s2 \"Hook\" 7..11");
    CHECK (clips() == Lines { "1..3 pat1", "5..11 pat1", "7..11 pat2" });

    run ("time.delete(bars=3..5)");
    CHECK (clips() == Lines { "1..3 pat1", "3..9 pat1", "5..9 pat2" });
    run ("time.delete(bars=5..9)");
    CHECK (get ("sections") == "sections: s1 \"Intro\" 1..5");
    CHECK (clips() == Lines { "1..3 pat1", "3..5 pat1" });
}

TEST_CASE_METHOD (SectionFixture, "automation moves with the song", "[sections]")
{
    run ("automation.set(Kick.vol, '1=-20dB 5=0dB 9=-20dB')");

    SECTION ("a cut in a ramp keeps both of its ends")
    {
        run ("automation.set(Kick.pan, '1=-20 5=0 9=-20'); time.insert(at=3, len=2bar)");
        CHECK (get ("Kick.pan.automation") == "t1.pan.automation 1=-20 3=-10_ 5=-10 7=0 11=-20");
    }

    SECTION ("a copy repeats the curve")
    {
        run ("section.copy(Hook)");
        CHECK (get ("Kick.vol.automation") == "t1.vol.automation 1=-20dB 5=0dB 9=-20dB_ 9=0dB 13=-20dB_ 13=-20dB");
    }

    SECTION ("taking bars out joins what is left")
    {
        run ("time.delete(bars=1..5)");
        CHECK (get ("Kick.vol.automation") == "t1.vol.automation 1=0dB 5=-20dB");
    }

    SECTION ("a value that never changes is left alone")
    {
        run ("automation.set(Kick.vol, '1=-6dB'); time.insert(at=3, len=2bar)");
        CHECK (get ("Kick.vol.automation") == "t1.vol.automation 1=-6dB");
    }
}

TEST_CASE_METHOD (SectionFixture, "a song is repeated to a length", "[sections]")
{
    const auto before = state();
    run ("automation.set(Kick.vol, '1=-20dB 5=0dB 9=-20dB'); song.repeat(to=20bar)");
    CHECK (clips() == Lines { "1..9 pat1", "13..17 pat2", "17..21 pat1", "5..9 pat2", "9..17 pat1" });
    CHECK (contains (get ("Kick.vol.automation"), "13=0dB"));
    REQUIRE (session.undo());
    CHECK (state() == before);

    CHECK (contains (errorFrom ("song.repeat(to=8bar)"), "has 8 bars already"));
    run ("clip.delete([c1, c2])");
    CHECK (contains (errorFrom ("song.repeat(to=8bar)"), "no clips"));
}
