#include "UiFixture.h"
#include "ui/review/ChangeText.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using Type = Marks::Type;

namespace
{
const char* const song = "k = track.add('Kick'); b = track.add('Bass')\n"
                         "clip.add(k, at=1, len=1bar, notes='1 3'); clip.add(b, at=1, len=2bar, notes='A1@1:2'); clip.add(b, at=5, len=2bar, notes='C2@1:2')";

const char* const idea = "## More kick\nnotes.add('c1', '2')\nnotes.delete('c1', where='beat>=3')\n"
                         "## Bass drops out\nclip.delete('c3')\n"
                         "## Later bass\nc2.start = 3\n"
                         "## Pad\np = track.add('Pad'); p.vol = -6dB\n"
                         "## Pad plays\nclip.add(p, at=1, len=1bar, notes='C3@1:4')";

struct ReviewFixture : test::UiFixture
{
    Review& review;

    explicit ReviewFixture (const char* script = idea) : UiFixture (song), review (*view->currentReview())
    {
        REQUIRE (problem.empty());
        propose (script);
        review.setOpen (true);
    }

    void propose (const char* script)
    {
        const auto p = proposals.create (script, "Idea", "agent");
        if (! p) FAIL (p.error().message);
    }

    const Marks& marks()        { return view->state().marks(); }

    const Review::Row* row (const juce::String& title)
    {
        for (auto& r : review.rows()) if (r.title == title) return &r;
        FAIL ("no row " + title);
        return nullptr;
    }

    const Marks::ClipMark* mark (Type type, int clip)
    {
        for (auto& m : marks().clips) if (m.type == type && m.shown().number == clip) return &m;
        return nullptr;
    }
};
}

TEST_CASE_METHOD (ReviewFixture, "a review lists a proposal by track in musical words, and marks what changes", "[ui][review]")
{
    REQUIRE (review.rows().size() == 5);
    CHECK (row ("More kick")->trackName == "Kick");
    CHECK (row ("More kick")->detail == "1 step added, 1 removed");
    CHECK (row ("Bass drops out")->detail == "1 clip removed");
    CHECK (row ("Later bass")->detail == "1 clip moved");
    CHECK (row ("Pad")->trackName == "Pad");
    CHECK (row ("Pad plays")->detail == "1 clip added, bar 1");

    REQUIRE (mark (Type::removed, 3) != nullptr);
    REQUIRE (mark (Type::changed, 2) != nullptr);
    CHECK (mark (Type::changed, 2)->hasMoved());
    REQUIRE (mark (Type::changed, 1) != nullptr);

    const auto* notes = marks().notesIn (view->state().scene.clip (1)->pattern, {});
    REQUIRE (notes != nullptr);
    const auto& kick = notes->begin()->second;
    REQUIRE (kick.size() == 2);
    CHECK (kick[0].type == Type::added);
    CHECK (kick[1].type == Type::removed);

    // Looking changes nothing.
    CHECK (session.project().tracks().size() == 2);
    review.setOpen (false);
    CHECK (marks().clips.empty());
}

TEST_CASE ("a review describes sections, which belong to the song", "[ui][review]")
{
    ReviewFixture ui ("section.add('Hook', at=5)");
    REQUIRE (ui.review.rows().size() == 1);
    CHECK (ui.review.rows()[0].trackName == "Song");
    CHECK (ui.review.rows()[0].title == "Section Hook added");
}

TEST_CASE_METHOD (ReviewFixture, "parts are ticked together with those they need, and only ticked ones are accepted", "[ui][review]")
{
    review.setChosen ("Pad", false);
    CHECK_FALSE (row ("Pad plays")->isChosen);
    CHECK (review.chosenCount() == 3);
    review.setChosen ("Pad plays", true);
    CHECK (row ("Pad")->isChosen);

    review.setChosen ("Pad", false);
    review.setChosen ("Bass drops out", false);
    CHECK_FALSE (mark (Type::removed, 3)->isChosen);
    CHECK (mark (Type::changed, 2)->isChosen);

    review.accept();
    CHECK (review.shown() == nullptr);
    CHECK (marks().clips.empty());
    CHECK (session.project().tracks().size() == 2);
    CHECK (view->state().scene.clip (3) != nullptr);
    CHECK (view->state().scene.clip (2)->start == 2 * view->state().scene.bar());

    REQUIRE (review.history (true).size() == 1);
    review.undoOrRedo (review.history (true).front());
    CHECK (view->state().scene.clip (2)->start == 0);
}

TEST_CASE ("a variation of a pattern is marked on the notes of the clip that gets it", "[ui][review]")
{
    ReviewFixture ui ("clip.unique('c1')\nnotes.add('c1', '4')");
    const int pattern = ui.view->state().scene.clip (1)->pattern;
    Selection selection;
    CHECK (ui.marks().notesIn (pattern, selection) == nullptr);
    selection.selectClip (1, 1, pattern);
    const auto* notes = ui.marks().notesIn (pattern, selection);
    REQUIRE (notes != nullptr);
    REQUIRE (notes->begin()->second.size() == 1);
    CHECK (notes->begin()->second[0].type == Type::added);
}

TEST_CASE_METHOD (ReviewFixture, "a proposal goes out of date by the user's edits, and can be done again on them", "[ui][review]")
{
    REQUIRE (session.run ("c2.start = 2", {}));
    review.setOpen (false);
    review.setOpen (true);
    CHECK (review.isOutOfDate());
    CHECK (row ("Later bass")->conflict.isNotEmpty());
    CHECK (row ("More kick")->conflict.isEmpty());

    review.setChosen ("Later bass", false);
    CHECK_FALSE (review.isOutOfDate());
    review.setChosen ("Later bass", true);
    review.renew();
    CHECK_FALSE (review.isOutOfDate());

    // A script that no longer works says so, and offers nothing to accept.
    REQUIRE (session.run ("clip.delete('c2')", {}));
    review.setOpen (false);
    review.setOpen (true);
    CHECK (review.problem().isNotEmpty());
    review.accept();
    CHECK (session.project().tracks().size() == 2);
}

TEST_CASE_METHOD (ReviewFixture, "listening to a proposal leaves the project alone and ends with the decision", "[ui][review]")
{
    const auto revision = session.revision();
    review.listenToProposed (true);
    CHECK (review.isListeningToProposed());
    review.setChosen ("Pad", false);
    CHECK (review.isListeningToProposed());
    CHECK (session.revision() == revision);
    review.reject();
    CHECK_FALSE (review.isListeningToProposed());
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (ReviewFixture, "a step by an agent can be undone together with what came after it", "[ui][review]")
{
    REQUIRE (session.run ("t1.vol = -3dB", { "Quieter", "agent" }));
    REQUIRE (session.run ("t1.vol = -9dB", {}));
    auto steps = review.history (true);
    REQUIRE (steps.size() == 1);
    CHECK (review.describe (steps[0]).joinIntoString ("|") == juce::String::fromUTF8 ("Kick: Volume 0 dB to \xe2\x88\x92" "3 dB"));
    CHECK (review.scriptOf (steps[0]) == "t1.vol = -3dB");
    CHECK (steps[0].undos == 2);
    review.undoOrRedo (steps[0]);
    CHECK (view->state().scene.track (1)->volume == Approx (0.0).margin (0.001));

    // It stays in the list and can come back, with what led to it but not what followed.
    steps = review.history (false);
    REQUIRE (steps.size() == 3);                // the song, the agent's and the user's
    CHECK (steps[1].isUndone);
    CHECK (steps[1].redos == 1);
    review.undoOrRedo (steps[1]);
    CHECK (view->state().scene.track (1)->volume == Approx (-3.0));
    CHECK_FALSE (review.history (false)[1].isUndone);
}

TEST_CASE_METHOD (ReviewFixture, "a step that was undone and overtaken stays in the history", "[ui][review]")
{
    REQUIRE (session.run ("t1.vol = -3dB", { "Quieter", "agent" }));
    REQUIRE (session.undo());
    REQUIRE (session.run ("t1.pan = 20", {}));
    const auto steps = review.history (true);
    REQUIRE (steps.size() == 1);
    CHECK (steps[0].isUndone);
    CHECK (steps[0].undos + steps[0].redos == 0);
    CHECK (review.describe (steps[0]).joinIntoString ("|").startsWith ("Kick: vol"));
}

TEST_CASE_METHOD (ReviewFixture, "what an agent adds comes into view, and is only offered while the song plays", "[ui][review]")
{
    commands::Session::ScriptOptions options;
    options.author = "agent";
    options.label = "More tracks";
    const auto add = [&]
    {
        std::string script;
        for (int i = 0; i < 20; ++i) script += "track.add('More')\n";
        script += "last = track.add('Last'); clip.add(last, at=1, len=1bar, notes='C3@1')";
        REQUIRE (session.run (script, options));
        for (int i = 0; i < 3; ++i) frame();
    };

    view->setSize (1600, 1000);
    auto& song = view->song();
    REQUIRE (song.viewState().scrollY == 0);
    for (int i = 0; i < 20; ++i) REQUIRE (session.run ("track.add('Mine')", {}));
    for (int i = 0; i < 3; ++i) frame();
    const auto top = song.viewState().scrollY;
    auto& bar = *find<HintBar> (*view);

    transport.play();
    add();
    CHECK (song.viewState().scrollY == top);
    CHECK (bar.said().endsWith ("Click here to see it"));
    click (bar, { 100, 10 });
    for (int i = 0; i < 3; ++i) frame();
    CHECK (song.viewState().scrollY > top);
    transport.stop();

    song.reveal (Destination { .track = 1 });
    for (int i = 0; i < 3; ++i) frame();
    add();
    CHECK (song.viewState().scrollY > top);
    CHECK (bar.said() == "agent: More tracks");
}

TEST_CASE ("the knobs of a new sound are listed with its track", "[ui][review]")
{
    ReviewFixture f ("sound.add('Warm Pad')");
    REQUIRE (f.review.rows().size() == 1);
    CHECK (f.review.rows().front().track != 0);
    CHECK (f.review.rows().front().detail == "Synth added, Reverb added");

    // What was chosen for a new effect is said.
    ReviewFixture chosen ("d = device.add(t2, 'filter'); d.cutoff = 500Hz");
    REQUIRE (chosen.review.rows().size() == 1);
    CHECK (chosen.review.rows().front().detail == "Filter: cutoff 1000 Hz to 500 Hz");
}
