#include "commands/SessionFixture.h"
#include "model/Patterns.h"
#include <catch2/generators/catch_generators.hpp>

/** Short passages that repeat inside a longer clip, and what cuts and lengthens them. */
using namespace daw;
using test::SessionFixture;

namespace
{
struct Fixture : SessionFixture
{
    std::vector<patterns::SongNote> notes (int track = 1)
    {
        return patterns::notesOn (dynamic_cast<const te::AudioTrack&> (*session.project().track (track)));
    }

    /** What plays in the bars from first to before last, as text. */
    std::string bars (int first, int last, int track = 1)
    {
        std::string text;
        const auto bar = session.project().ticksPerBar();
        for (auto& n : notes (track))
            if (n.start >= (first - 1) * bar && n.start < (last - 1) * bar)
                text += std::to_string (n.start) + "-" + std::to_string (n.end) + ":" + std::to_string (n.pitch) + "v" + std::to_string (n.velocity) + " ";
        return text;
    }
};
}

TEST_CASE_METHOD (Fixture, "a clip is added with a short passage that repeats", "[clips]")
{
    run ("k = track.add('Kick'); c = clip.add(k, at=1, len=8bar, loop=4bar, notes='C4@1 | E4@1')");
    CHECK (contains (get ("pat1.len"), "=16"));
    CHECK (contains (get ("c1.len"), "=32"));
    CHECK (notes().size() == 4);

    run ("clip.add(t1, at=9, loop=2bar)");                                  // to be filled in
    CHECK (contains (get ("c2.len"), "=8"));
    CHECK (contains (errorFrom ("clip.add(t1, at=17, len=8bar, loop=1bar, notes='1 | 1')"), "longer than loop=4"));
}

TEST_CASE_METHOD (Fixture, "a bar cut out with its own notes changes alone", "[clips]")
{
    run ("k = track.add('Kick'); c = clip.add(k, at=1, len=8bar, notes='1 2.5 3 1..4.75/.25%50')\nk.root = C2");
    const auto before = bars (1, 9), others = bars (1, 8);

    SECTION ("the cut itself is never heard, whether the notes are shared or not")
    {
        const auto own = GENERATE ("", ", own=on");
        run ("clip.split(c1, at=8" + std::string (own) + ")");
        CHECK (bars (1, 9) == before);
        CHECK (contains (get ("c1.len"), "=28"));
    }

    SECTION ("a hit goes into the new piece only")
    {
        run ("d = clip.split(c1, at=8, own=on); notes.add(d, '1.5')");
        CHECK (bars (1, 8) == others);
        CHECK (bars (8, 9) != before.substr (others.size()));
        REQUIRE (session.undo());
        CHECK (bars (1, 9) == before);
        CHECK (! contains (get ("patterns"), "pat2"));
    }

    SECTION ("without it, both parts share their notes")
    {
        run ("clip.split(c1, at=8); notes.add(pat1, '1.5')");
        CHECK (bars (1, 8) != others);
    }
}

TEST_CASE_METHOD (Fixture, "a passage gets longer without a change in the sound", "[clips]")
{
    run ("song.swing = 62\nk = track.add('Kick'); c = clip.add(k, at=1, len=8bar, notes='1:.5 1.25 2.75v80 E4@1..4.75/.25%50 4:3 | E4@1..4.75/.25%30')\n"
         "notes.add(c, '1:.25 | - | 1')");                                 // a note past the end, which doesn't play
    const auto before = bars (1, 9);

    const auto to = GENERATE (4, 8);
    const auto outcome = run ("pattern.repeat(pat1, to=" + std::to_string (to) + "bar)");
    CHECK (outcome.notices.empty());
    CHECK (contains (get ("pat1.len"), to == 4 ? "=16" : "=32"));
    CHECK (bars (1, 9) == before);

    // Now each round is by itself.
    run ("notes.add(pat1, '- | - | 4.75')");
    CHECK (bars (1, 3) == before.substr (0, bars (1, 3).size()));
    CHECK (bars (1, 9) != before);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (contains (get ("pat1.len"), "=8"));
    CHECK (bars (1, 9) == before);
}

TEST_CASE_METHOD (Fixture, "notes with a chance fall alike however often a passage is lengthened", "[clips]")
{
    const std::string some = "1..4.75/.25%50";
    const auto lengthened = [&] (const std::string& to)
    {
        const auto before = bars (1, 13);
        const auto outcome = run ("pattern.repeat(pat1, to=" + to + ")");
        CHECK (outcome.notices.empty());
        CHECK (bars (1, 13) == before);
    };

    SECTION ("after it was cut shorter")
    {
        run ("k = track.add('Kick'); clip.add(k, at=1, len=12bar, notes='" + some + " | " + some + " | " + some + " | " + some + "')");
        lengthened ("12bar");
        run ("pat1.len = 2bar");
        lengthened ("4bar");
        lengthened ("12bar");
    }

    SECTION ("in uneven steps, of which only the first is heard")
    {
        run ("k = track.add('Kick'); clip.add(k, at=1, len=12bar, notes='" + some + "')");
        CHECK (run ("pattern.repeat(pat1, to=6)").notices.size() == 1);
        lengthened ("3bar");
        lengthened ("6bar");
        CHECK (run ("pattern.repeat(pat1, to=10bar)").notices.size() == 1);
        lengthened ("20bar");
    }

    SECTION ("on both sides of a cut")
    {
        run ("k = track.add('Kick'); clip.add(k, at=1, len=12bar, notes='" + some + "')");
        lengthened ("2bar");
        const auto before = bars (1, 13);
        run ("clip.split(c1, at=6, own=on)");
        CHECK (bars (1, 13) == before);
        run ("pattern.repeat(pat2, to=8bar)");
        CHECK (bars (1, 13) == before);
    }
}

TEST_CASE_METHOD (Fixture, "a passage that no longer fits its clip says so", "[clips]")
{
    run ("k = track.add('Kick'); c = clip.add(k, at=1, len=8bar, loop=2bar, notes='1 | 3')");
    run ("clip.place(pat1, at=20, len=3bar)");
    const auto outcome = run ("pattern.repeat(pat1, to=3bar)");
    REQUIRE (outcome.notices.size() == 1);
    CHECK (contains (outcome.notices.front(), "c1 now repeats after 12 beats"));
    CHECK (contains (errorFrom ("pattern.repeat(pat1, to=2bar)"), "12 beats long already"));
}

TEST_CASE_METHOD (Fixture, "cutting off a bar and lengthening a passage leave the rest of the song as it sounds", "[clips][render]")
{
    run ("song.tempo = 160\nb = track.add('Bass'); device.add(b, 'bass808'); clip.add(b, at=1, len=4bar, loop=1bar, notes='C2@1:0.5 E2@2:0.5%50 E2@3:0.5%50 E2@4:0.5%50')");
    const auto before = renderAudio (session.project());

    /** The largest difference in the first bars. */
    const auto difference = [&] (int numBars)
    {
        const auto now = renderAudio (session.project());
        const auto length = (int) (numBars * 4 * 60.0 / 160 * 44100);
        REQUIRE (now.getNumSamples() >= length);
        REQUIRE (before.getNumSamples() >= length);
        float most = 0;
        for (int i = 0; i < length; ++i) most = std::max (most, std::abs (now.getSample (0, i) - before.getSample (0, i)));
        return most;
    };

    run ("pattern.repeat(pat1, to=2bar)");
    CHECK (difference (4) < 0.0001f);
    run ("c = clip.split(c1, at=4, own=on); notes.add(c, '- | G2@2:0.5')");
    CHECK (difference (3) < 0.0001f);
    CHECK (difference (4) > 0.01f);
}
