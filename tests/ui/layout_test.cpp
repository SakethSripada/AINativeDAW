#include "ui/shell/layout/DropTarget.h"
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace daw::ui;
using namespace daw::ui::layout;

namespace
{
const juce::Rectangle<int> window { 6, 74, 1588, 902 }, smallWindow { 6, 74, 1088, 600 };

Layout read (const std::string& text)
{
    const auto l = Layout::parse (text);
    INFO (text);
    REQUIRE (l);
    return *l;
}

std::string mainOf (const Layout& l)
{
    const auto text = l.toText();
    return text.substr (5, text.find ('\n') - 5);
}

/** Every view in one place, no row of one, no row in a row. */
bool isSound (const Layout& l)
{
    std::array<int, numViews> seen {};
    const std::function<bool (const Node&, int)> isNodeSound = [&] (const Node& n, int parent)
    {
        if (n.kind == Node::Kind::tabs)
        {
            for (auto v : n.views) ++seen[(std::size_t) v];
            return ! n.views.empty() && n.current >= 0 && n.current < (int) n.views.size() && ! (n.isFolded && n.contains (View::song));
        }
        return n.children.size() >= 2 && (int) n.kind != parent
            && std::all_of (n.children.begin(), n.children.end(), [&] (auto& c) { return isNodeSound (c, (int) n.kind); });
    };
    const bool isTreeSound = isNodeSound (l.main, -1);
    for (auto& c : l.closed) ++seen[(std::size_t) c.view];
    return isTreeSound && std::all_of (seen.begin(), seen.end(), [] (int n) { return n == 1; });
}

juce::Rectangle<int> areaOf (const Layout& l, View v, juce::Rectangle<int> area = window)
{
    const auto solved = solve (l.main, area, l.asked);
    return solved.groupOf (l.main, v)->area;
}
}

TEST_CASE ("a layout is written as text and read again", "[ui][layout]")
{
    const auto usual = Layout::usual (window);
    CHECK (usual.toText() == "main row(library:280 column(song steps*+notes+sound+mixer:496))\nclosed proposals edge right:268\nclosed history tab 1 proposals");
    CHECK (read (usual.toText()) == usual);
    CHECK (isSound (usual));

    CHECK (read ("main row(notes mixer)\r\nclosed steps edge bottom\r\n").toText() == "main row(notes mixer)\nclosed steps edge bottom");
    CHECK (mainOf (read ("main row(row(library notes) column(mixer))")) == "row(library notes mixer)");

    for (auto* bad : { "", "main", "main row(", "main notes+notes", "main row(notes notes)", "main lamp", "main notes x", "window 0 0 5 5 notes", "main notes:99999999",
                       "main notes\nnonsense", "closed notes edge left", "main song\nclosed notes lamp", "main song\nclosed song edge left" })
    {
        INFO (bad);
        CHECK_FALSE (Layout::parse (bad));
    }

    // A view that an older text doesn't know opens beside its own kind, or at its usual side.
    auto old = read ("main column(song steps+notes*:350)");
    old.open (View::mixer);
    old.open (View::history);
    CHECK (mainOf (old) == "row(column(song steps+notes+mixer*:350) history:268)");
}

TEST_CASE ("the layouts of the program fill windows of every size", "[ui][layout]")
{
    // The lower part has more than half of the height, within limits. The library is open from 1500.
    CHECK (areaOf (Layout::usual (smallWindow), View::steps, smallWindow).getHeight() == 340);
    CHECK (areaOf (Layout::usual ({ 6, 74, 1428, 800 }), View::steps, { 6, 74, 1428, 800 }).getHeight() == 440);
    CHECK (areaOf (Layout::usual ({ 6, 74, 1908, 980 }), View::steps, { 6, 74, 1908, 980 }).getHeight() == 520);
    CHECK_FALSE (Layout::usual ({ 0, 0, 1428, 800 }).isOpen (View::library));
    CHECK (Layout::usual ({ 0, 0, 1500 - 2 * gutter, 800 }).isOpen (View::library));

    for (const auto area : { window, smallWindow })
        for (auto* make : { &Layout::usual, &Layout::writing, &Layout::mixing, &Layout::soundDesign })
        {
            const auto l = make (area);
            INFO (l.toText());
            CHECK (isSound (l));
            CHECK (fits (l.main, area));
        }

    // A wider window widens the song and nothing else.
    const auto usual = Layout::usual (window);
    CHECK (areaOf (usual, View::library, window.withWidth (2400)) == juce::Rectangle<int> (window.getX(), window.getY(), 280, window.getHeight()));
    CHECK (areaOf (usual, View::notes, window.withWidth (2400).withHeight (1200)).getHeight() == areaOf (usual, View::notes).getHeight());

    // Too small, the library folds by itself, and it comes back.
    const auto small = solve (usual.main, { 0, 0, 600, 600 });
    CHECK (small.groupOf (usual.main, View::library)->isFolded);
    CHECK_FALSE (small.groupOf (usual.main, View::song)->isFolded);
    CHECK_FALSE (usual.group (View::library)->isFolded);
}

TEST_CASE ("views move beside, along a side and among tabs", "[ui][layout]")
{
    auto l = read ("main row(library:232 column(song steps+notes*+mixer+sound:350))\nclosed proposals edge right:268\nclosed history tab 1 proposals");
    CHECK (l.move (View::mixer, { Place::Kind::beside, View::song, Side::right, -1, 400 }));
    CHECK (mainOf (l) == "row(library:232 column(row(song mixer:400) steps+notes*+sound:350))");
    CHECK (l.move (View::mixer, { Place::Kind::edge, {}, Side::right, -1, 400 }));
    CHECK (mainOf (l) == "row(library:232 column(song steps+notes*+sound:350) mixer:400)");
    CHECK (l.move (View::mixer, { Place::Kind::tab, View::notes, Side::left, 0 }));
    CHECK (mainOf (l) == "row(library:232 column(song mixer*+steps+notes+sound:350))");
    CHECK (l.move (View::mixer, { Place::Kind::tab, View::notes, Side::left, 4 }));      // to the end of its own row
    CHECK (mainOf (l) == "row(library:232 column(song steps+notes+sound+mixer*:350))");
    CHECK (l.move (View::steps, { Place::Kind::edge, {}, Side::bottom, -1, 300 }, true));
    CHECK (mainOf (l) == "column(row(library:232 song) steps+notes+sound+mixer*:300)");
    CHECK_FALSE (l.move (View::steps, { Place::Kind::tab, View::mixer }, true));

    auto last = read ("main song");
    CHECK_FALSE (last.move (View::song, { Place::Kind::edge, {}, Side::left }));
    last.close (View::song);
    CHECK (last.isOpen (View::song));
}

TEST_CASE ("a closed view comes back to its place, whatever kind of place that is", "[ui][layout]")
{
    for (auto* text : { "main row(library:232 column(song steps+notes*+mixer+sound:350) history:268)", "main row(library:232 song notes:500)",
                        "main row(column(library:300 history) column(song notes:300 mixer:292):900)", "main column(row(song notes:500) mixer:300)" })
        for (int i = 0; i < numViews; ++i)
        {
            auto l = read (text);
            const auto v = (View) i;
            if (! l.isOpen (v)) continue;
            INFO (infoOf (v).name << " in " << text);
            l.open (v);
            settle (l, window);
            const auto before = areaOf (l, v);
            l.close (v);
            CHECK_FALSE (l.isOpen (v));
            auto again = read (l.toText());         // also over a restart
            again.open (v);
            INFO ("came back as " << mainOf (again));
            if (v == View::song) CHECK (fits (again.main, window));       // its neighbors take their usual size
            else                 CHECK (areaOf (again, v) == before);
        }
}

TEST_CASE ("views closed one after another come back to the same part of the window, in any order", "[ui][layout]")
{
    const std::vector editors { View::steps, View::notes, View::sound, View::mixer };
    const auto start = Layout::usual (window);
    auto order = editors;

    do
    {
        auto l = start;
        for (auto v : editors) l.close (v);
        l = read (l.toText());
        for (auto v : order)
        {
            l.open (v);
            INFO ("opened " << infoOf (v).name << ", now " << mainOf (l));
            CHECK (areaOf (l, v) == areaOf (start, View::steps));
        }
        CHECK (l.group (View::steps)->views.size() == editors.size());
    }
    while (std::next_permutation (order.begin(), order.end()));

    // Texts written by hand may name neighbors in a circle.
    auto circle = read ("main song\nclosed steps tab 0 notes\nclosed notes tab 0 steps");
    circle.open (View::steps);
    CHECK (circle.isInFront (View::steps));
}

TEST_CASE ("groups folded side by side are one row of tabs, and those below each other one strip", "[ui][layout]")
{
    const auto open = read ("main column(song row(steps*+notes+sound mixer:500):463)");
    auto l = open;
    l.fold (View::steps);
    l.fold (View::mixer);

    const auto steps = areaOf (l, View::steps), mixer = areaOf (l, View::mixer);
    CHECK (areaOf (l, View::song).getHeight() == window.getHeight() - gutter - tabRow);
    CHECK (steps.getHeight() == tabRow);
    CHECK (mixer.getHeight() == tabRow);
    CHECK (mixer.getX() == steps.getRight() + gutter);
    CHECK (mixer.getRight() == window.getRight());
    const auto solved = solve (l.main, window);
    CHECK_FALSE (solved.groupOf (l.main, View::mixer)->isUpright);

    // The edge above can't make them any smaller. Pulled up, it opens them.
    REQUIRE (solved.edges.size() == 1);
    auto pulled = l;
    moveEdge (pulled, window, solved.edges[0], 100);
    CHECK (areaOf (pulled, View::song) == areaOf (l, View::song));
    CHECK (areaOf (pulled, View::mixer) == mixer);
    moveEdge (pulled, window, solved.edges[0], -400);
    CHECK (pulled.isInFront (View::steps));
    CHECK (pulled.isInFront (View::mixer));
    CHECK (areaOf (pulled, View::mixer).getHeight() == tabRow + 400);

    // One that opens finds its size again, with the other as a strip beside it.
    l.open (View::steps);
    CHECK (areaOf (l, View::steps).getHeight() == 463);
    CHECK (areaOf (l, View::mixer) == window.withTop (window.getBottom() - 463).withLeft (window.getRight() - tabRow));
    l.open (View::mixer);
    CHECK (l == open);

    auto side = read ("main row(song column(proposals*+history- mixer-):268)");
    CHECK (areaOf (side, View::proposals).getWidth() == tabRow);
    CHECK (areaOf (side, View::mixer).getBottom() == window.getBottom());
    CHECK (areaOf (side, View::mixer).getHeight() > tabRow);
}

TEST_CASE ("one group is always open", "[ui][layout]")
{
    auto l = read ("main column(song row(steps history):400)");
    l.fold (View::steps);
    l.fold (View::history);
    CHECK (l.group (View::history)->isFolded);          // the song is still there
    l.close (View::song);
    CHECK (l.isInFront (View::steps));
    CHECK_FALSE (l.canFold (View::steps));
    l.fold (View::steps);
    CHECK (l.isInFront (View::steps));
    l.open (View::history);
    CHECK (l.canFold (View::steps));

    CHECK (read ("main row(history- steps-)").isInFront (View::steps));         // saved by an earlier version
}

TEST_CASE ("where not all have room, only those fold that help, and the one asked for last", "[ui][layout]")
{
    auto l = read ("main row(library:280 column(song:170 steps*+notes+sound:360 mixer:300))");
    const auto isFolded = [&] (View v) { return solve (l.main, smallWindow, l.asked).groupOf (l.main, v)->isFolded; };
    CHECK (isFolded (View::mixer));
    CHECK_FALSE (isFolded (View::steps));
    CHECK_FALSE (isFolded (View::library));             // only height is missing

    const auto tree = l.main;
    ask (l, View::steps, smallWindow);                  // is open, so nothing changes
    CHECK (isFolded (View::mixer));
    ask (l, View::mixer, smallWindow);
    CHECK_FALSE (isFolded (View::mixer));
    CHECK (isFolded (View::steps));
    CHECK_FALSE (isFolded (View::library));
    CHECK (l.main == tree);
    CHECK (read (l.toText()).main == tree);

    // Pulling its edge asks for a folded one too.
    const auto edges = solve (l.main, smallWindow, l.asked).edges;
    const auto above = std::find_if (edges.begin(), edges.end(), [] (auto& e) { return ! e.isUpright; });
    REQUIRE (above != edges.end());
    moveEdge (l, smallWindow, *above, -10);
    CHECK (isFolded (View::steps));
    moveEdge (l, smallWindow, *above, -40);
    CHECK_FALSE (isFolded (View::steps));
    CHECK (l.main == tree);
}

TEST_CASE ("opening always shows the view", "[ui][layout]")
{
    auto l = Layout::usual (window);
    l.open (View::mixer);
    CHECK (l.isInFront (View::mixer));
    l.fold (View::mixer);
    CHECK_FALSE (l.isInFront (View::mixer));
    l.open (View::mixer);
    CHECK (l.isInFront (View::mixer));

    l.maximize (View::mixer, true);
    CHECK_FALSE (l.isInFront (View::song));
    l.open (View::notes);
    CHECK (l.maximized == View::notes);             // the tab beside it takes its place
    l.maximize (View::song, true);
    l.open (View::notes);
    CHECK_FALSE (l.maximized);
    CHECK (l.isInFront (View::notes));

    l.fold (View::song);
    CHECK (l.isInFront (View::song));
}

TEST_CASE ("an edge pushes what is behind the neighbor, folds it when pulled far, and opens it again", "[ui][layout]")
{
    const auto start = read ("main row(library:232 song notes:500 history:268)");
    const auto edges = solve (start.main, window).edges;
    const auto widthAfter = [&] (int edge, int by, View v)
    {
        auto l = start;
        moveEdge (l, window, edges[(std::size_t) edge], by);
        return areaOf (l, v).getWidth();
    };

    CHECK (widthAfter (0, 40, View::library) == 272);
    const int slack = areaOf (start, View::song).getWidth() - infoOf (View::song).smallestWidth + 500 - infoOf (View::notes).smallestWidth + 28;
    CHECK (widthAfter (0, slack, View::song) == infoOf (View::song).smallestWidth);
    CHECK (widthAfter (0, slack, View::notes) == infoOf (View::notes).smallestWidth);
    CHECK (widthAfter (0, slack, View::history) == infoOf (View::history).smallestWidth);
    CHECK (widthAfter (0, slack + 60, View::notes) == infoOf (View::notes).smallestWidth);

    auto l = start;
    moveEdge (l, window, edges[0], -200);
    CHECK (l.group (View::library)->isFolded);
    CHECK (areaOf (l, View::library).getWidth() == tabRow);
    CHECK (solve (l.main, window).groups.back().area.getRight() == window.getRight());

    moveEdge (l, window, solve (l.main, window).edges[0], 10);
    CHECK (l.group (View::library)->isFolded);
    moveEdge (l, window, solve (l.main, window).edges[0], 100);
    CHECK_FALSE (l.group (View::library)->isFolded);
    CHECK (areaOf (l, View::library).getWidth() == infoOf (View::library).smallestWidth);

    resetEdge (l, window, solve (l.main, window).edges[0]);
    CHECK (areaOf (l, View::library).getWidth() == infoOf (View::library).usualWidth);
    auto usual = Layout::usual (window);
    moveEdge (usual, window, solve (usual.main, window).edges[1], -150);
    CHECK (areaOf (usual, View::notes).getHeight() == 646);
    resetEdge (usual, window, solve (usual.main, window).edges[1]);
    CHECK (areaOf (usual, View::notes).getHeight() == 496);
}

TEST_CASE ("a drop says where the view would go, and offers no place that changes nothing", "[ui][layout]")
{
    const auto usual = Layout::usual (window);
    const auto song = areaOf (usual, View::song), lower = areaOf (usual, View::steps);
    const auto wordsAt = [&] (View v, juce::Point<int> p, bool whole = false)
    {
        const auto t = dropTargetAt (usual, v, whole, window, p, {});
        return t ? t->words : std::string();
    };

    CHECK (wordsAt (View::mixer, { song.getRight() - 60, song.getCentreY() }) == "Right of Song");
    CHECK (wordsAt (View::mixer, song.getCentre()) == "Tab with Song");
    CHECK (wordsAt (View::mixer, { window.getRight() - 5, song.getCentreY() }) == "Along the right side");
    CHECK (wordsAt (View::library, { window.getRight() - 5, song.getCentreY() }) == "Along the right side");
    CHECK (wordsAt (View::mixer, { window.getX() + 100, window.getCentreY() }) == "Tab with Library");
    CHECK (wordsAt (View::library, { window.getX() + 2, window.getCentreY() }).empty());       // where it is
    CHECK (wordsAt (View::mixer, lower.getCentre()).empty());                                  // its own group
    CHECK (wordsAt (View::mixer, { lower.getRight() - 60, lower.getCentreY() }) == "Right of Steps");
    CHECK (wordsAt (View::mixer, { -500, -500 }).empty());
}

TEST_CASE ("whatever is done to a layout, it stays sound and every preview is what the drop does", "[ui][layout]")
{
    std::mt19937 random { 7 };
    auto l = Layout::usual (window);
    int drops = 0;

    for (int i = 0; i < 20000; ++i)
    {
        const auto pick = [&] (int n) { return (int) (random() % (unsigned) n); };
        const auto v = (View) pick (numViews);
        const auto before = l;
        INFO ("step " << i << ", " << infoOf (v).name << ", from\n" << before.toText());

        switch (pick (7))
        {
            case 0: l.close (v); break;
            case 1: l.open (v); REQUIRE (l.isInFront (v)); break;
            case 2: l.fold (v); break;
            case 3: l.maximize (v, pick (2) == 0); break;
            case 4:
                if (const auto edges = solve (l.main, window).edges; ! edges.empty() && ! l.maximized) moveEdge (l, window, edges[(std::size_t) pick ((int) edges.size())], pick (800) - 400);
                break;

            default:
            {
                if (! l.isOpen (v)) break;
                const bool whole = pick (3) == 0;
                const auto held = whole ? l.group (v)->front() : v;
                const auto t = dropTargetAt (l, held, whole, window, { window.getX() + pick (window.getWidth()), window.getY() + pick (window.getHeight()) }, {});
                if (! t) break;
                ++drops;
                REQUIRE (l.move (held, t->place, whole));
                ask (l, held, window);
                REQUIRE (areaOf (l, held) == t->preview);
                REQUIRE (l.isInFront (held));
            }
        }

        INFO ("to\n" << l.toText());
        REQUIRE (isSound (l));
        REQUIRE_FALSE (l.main.isAllFolded());
        for (auto& g : solve (l.main, window, l.asked).groups) REQUIRE ((window.contains (g.area) && g.area.getWidth() >= tabRow && g.area.getHeight() >= tabRow));
        const auto again = Layout::parse (l.toText());
        REQUIRE (again);
        REQUIRE (again->toText() == l.toText());
    }

    CHECK (drops > 2000);
}
