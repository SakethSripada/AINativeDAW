#include "model/Ids.h"
#include "commands/DrumLanes.h"
#include "commands/ReadyPatternCommands.h"
#include "commands/SessionFixture.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "library/ReadyPatterns.h"
#include "model/Patterns.h"
#include <map>
#include <set>

/** Whether the ready patterns are right as music, as far as rules can say, and end up where they should. */
using namespace daw;
using daw::library::ReadyPattern;
using daw::notation::Note;
using daw::notation::Ticks;
using daw::test::SessionFixture;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat, step = beat / 4;

std::vector<Note> notesOf (const ReadyPattern& p)
{
    const auto lanes = p.kind == "drums" ? commands::kitLanes (0) : std::vector<notation::Lane>();
    notation::NotesContext context;
    context.lanes = lanes;
    context.ticksPerBar = p.meter.bar();
    auto parsed = notation::parseNotes (p.notes, context);
    INFO (p.name);
    if (! parsed) FAIL (parsed.error().message);
    auto notes = (*parsed)[0];
    std::ranges::sort (notes);
    return notes;
}

std::vector<Note> of (const std::vector<Note>& notes, std::string_view drum)
{
    const auto lanes = commands::kitLanes (0);
    const int key = std::ranges::find (lanes, drum, &notation::Lane::name)->pitch;
    std::vector<Note> own;
    std::ranges::copy_if (notes, std::back_inserter (own), [&] (auto& n) { return n.pitch == key; });
    return own;
}

bool hits (const std::vector<Note>& notes, double atBeat)
{
    return std::ranges::any_of (notes, [&] (auto& n) { return n.start == (Ticks) ((atBeat - 1) * (double) beat); });
}

int lettersOfRoot (const juce::String& chord)       { return chord.length() > 1 && (chord[1] == 'b' || chord[1] == '#') ? 2 : 1; }
int rootOf (const juce::String& chord)              { return MusicalKey::parse (chord.substring (0, lettersOfRoot (chord)))->root; }

/** The notes of "Abmaj7", as pitches within the octave. */
std::set<int> chordNotes (const juce::String& name)
{
    const auto kind = name.substring (lettersOfRoot (name));
    const auto* shape = dsp::findChord (kind.isEmpty() ? "maj" : kind == "m" ? "min" : kind.toStdString());
    REQUIRE (shape != nullptr);
    std::set<int> notes;
    for (int interval : shape->notes()) notes.insert ((rootOf (name) + interval) % 12);
    return notes;
}

const std::vector<std::string> styles { "Hip Hop", "Trap", "House", "Techno", "Drill", "Lo-fi", "Drum and Bass", "Pop", "Funk", "Eighties", "Latin", "Afro", "Garage", "RnB", "Ballad", "Blues", "Waltz", "Folk" };
const ReadyPattern& named (const std::string& name)
{
    const auto found = library::readyPattern (name);
    if (! found) FAIL (found.error().message);
    return **found;
}
}

TEST_CASE ("every style has a beat, a variation, a fill, a bass line, chords and a melody", "[ready]")
{
    for (auto& style : styles)
        for (auto* part : { " Beat", " Beat Variation", " Fill", " Bass Line", " Chords", " Melody" })
        {
            const auto& p = named (style + part);
            INFO (p.name);
            const auto notes = notesOf (p);
            const int bars = notation::countBars (p.notes);
            CHECK (bars == (p.kind != "drums" ? 4 : p.role == "fill" ? 1 : 2));
            CHECK (notes.front().start >= 0);
            for (auto& n : notes) CHECK (n.start + (p.kind == "drums" ? 1 : n.length) <= bars * p.meter.bar());

            const auto sound = library::Catalog::get().choose (p.sound);
            if (! sound) FAIL_CHECK (sound.error().message);
            else CHECK ((sound->type == library::SoundEntry::Type::kit) == (p.kind == "drums"));
            CHECK ((p.tempo >= 60 && p.tempo <= 180));
        }

    CHECK (library::readyPatterns().size() == styles.size() * 6);
}

TEST_CASE ("beats have what makes their style", "[ready]")
{
    // Where the backbeat falls, in beats from the start of two bars.
    const std::map<std::string, std::vector<double>> backbeats
    {
        { "Hip Hop", { 2, 4, 6, 8 } }, { "Trap", { 3, 7 } }, { "House", { 2, 4, 6, 8 } }, { "Drill", { 3, 8 } }, { "Lo-fi", { 2, 4, 6, 8 } }, { "Drum and Bass", { 2, 4, 6, 8 } },
        { "Pop", { 2, 4, 6, 8 } }, { "Funk", { 2, 4, 6, 8 } }, { "Eighties", { 2, 4, 6, 8 } }, { "Garage", { 2, 4, 6, 8 } }, { "RnB", { 2, 4, 6, 8 } }
    };

    for (auto& [style, beats] : backbeats)
    {
        const auto notes = notesOf (named (style + " Beat"));
        auto loud = of (notes, "snare");
        const auto claps = of (notes, "clap");
        loud.insert (loud.end(), claps.begin(), claps.end());
        for (double at : beats) { INFO (style << " " << at); CHECK (hits (loud, at)); }
    }

    for (auto* style : { "House", "Techno", "Latin" })
        for (double at = 1; at <= 8; ++at) { INFO (style << " " << at); CHECK (hits (of (notesOf (named (std::string (style) + " Beat")), "kick"), at)); }

    // The two sides of a son clave, and the tresillo under a dembow.
    const auto clave = of (notesOf (named ("Latin Beat Variation")), "clave");
    CHECK (clave.size() == 5);
    for (double at : { 1.0, 2.5, 4.0, 6.0, 7.0 }) CHECK (hits (clave, at));
    for (double at : { 1.75, 2.5, 3.75, 4.5 }) CHECK (hits (of (notesOf (named ("Latin Beat")), "snare"), at));
}

TEST_CASE ("every beat can be played: it begins, hats don't fight, ghost notes are soft", "[ready]")
{
    for (auto& p : library::readyPatterns())
    {
        if (p.kind != "drums") continue;
        INFO (p.name);
        const auto notes = notesOf (p);
        CHECK (hits (of (notes, "kick"), 1));

        const auto hat = of (notes, "hat"), open = of (notes, "openHat");
        for (auto& o : open) CHECK (std::ranges::none_of (hat, [&] (auto& h) { return h.start == o.start; }));

        std::set<std::pair<Ticks, int>> places;
        for (auto& n : notes) { INFO (n.start << " " << n.pitch); CHECK (places.insert ({ n.start, n.pitch }).second); }

        // Loud and soft differ, or it sounds like a machine that nobody has set.
        const auto [soft, loud] = std::ranges::minmax (notes, {}, &Note::velocity);
        CHECK (loud.velocity - soft.velocity >= 20);
    }

    for (auto& style : styles)
    {
        INFO (style);
        const auto basic = notesOf (named (style + " Beat")), other = notesOf (named (style + " Beat Variation")), fill = notesOf (named (style + " Fill"));
        const auto placesOf = [] (auto& notes) { std::set<std::pair<Ticks, int>> all; for (auto& n : notes) all.insert ({ n.start, n.pitch }); return all; };
        const auto a = placesOf (basic), b = placesOf (other);
        std::vector<std::pair<Ticks, int>> shared;
        std::ranges::set_intersection (a, b, std::back_inserter (shared));
        const double likeness = (double) shared.size() / (double) std::max (a.size(), b.size());
        CHECK (likeness > 0.25);
        CHECK (likeness < 0.95);

        const auto length = named (style + " Fill").meter.bar();

        // A fill gets busier toward its end, which leads into the next bar.
        const auto lastHalf = std::ranges::count_if (fill, [&] (auto& n) { return n.start >= length / 2 && n.pitch != 42 && n.pitch != 36; });
        const auto firstHalf = std::ranges::count_if (fill, [&] (auto& n) { return n.start < length / 2 && n.pitch != 42 && n.pitch != 36; });
        CHECK (lastHalf > firstHalf);
        CHECK (std::ranges::any_of (fill, [&] (auto& n) { return n.start >= length - beat / 2; }));
    }
}

TEST_CASE ("bass lines, chords and melodies are in key and fit their chords", "[ready]")
{
    for (auto& p : library::readyPatterns())
    {
        if (p.kind == "drums") continue;
        INFO (p.name);
        const auto notes = notesOf (p);
        const auto key = MusicalKey::parse (p.key);
        REQUIRE (key);
        const auto chords = juce::StringArray::fromTokens (juce::String (p.chords), " ", {});
        REQUIRE (chords.size() == 4);
        int strong = 0, fitting = 0;
        const auto bar = p.meter.bar();

        for (auto& n : notes)
        {
            INFO ("bar " << n.start / bar + 1 << " beat " << (double) (n.start % bar) / (double) beat + 1 << " " << pitchName (n.pitch));
            CHECK (key->contains (n.pitch));
            // What is held into the next bar sounds its chord early.
            const int barOf = (int) ((n.start + n.length > (n.start / bar + 1) * bar ? n.start + n.length : n.start) / bar);
            const auto chord = chordNotes (chords[barOf % 4]);
            const bool isFitting = chord.contains (n.pitch % 12);

            if (p.kind == "bass")
            {
                CHECK ((n.pitch >= 28 && n.pitch <= 48));
                const bool isFirst = std::ranges::none_of (notes, [&] (auto& other) { return other.start / bar == n.start / bar && other.start < n.start; });
                const bool isEarly = std::ranges::any_of (notes, [&] (auto& other) { return other.start < n.start / bar * bar && other.start + other.length > n.start / bar * bar && other.pitch % 12 == rootOf (chords[(int) (n.start / bar)]); });
                if (isFirst && ! isEarly) CHECK (n.pitch % 12 == rootOf (chords[(int) (n.start / bar)]));
            }

            if (p.kind == "melody") CHECK ((n.pitch >= 58 && n.pitch <= 80));

            // Passing notes are short or off the beat; what is long or on it belongs to the chord.
            if (n.length >= beat || n.start % (2 * beat) == 0) { ++strong; fitting += isFitting; }
        }

        CHECK (fitting >= strong * 0.65);

        if (p.kind == "chords")
            for (std::size_t i = 0; i < notes.size(); ++i)
            {
                std::vector<int> together;
                for (auto& n : notes) if (n.start == notes[i].start) together.push_back (n.pitch);
                std::ranges::sort (together);
                for (std::size_t k = 1; k < together.size(); ++k) CHECK ((together[k] - together[k - 1] >= 2 || together[k] > 60 || together[k - 1] >= 53));     // no mud below
            }

        if (p.kind == "melody")
            for (std::size_t i = 1; i < notes.size(); ++i) { INFO (notes[i].start); CHECK (std::abs (notes[i].pitch - notes[i - 1].pitch) <= 9); }
    }
}

TEST_CASE ("chords move by short steps from one to the next", "[ready]")
{
    for (auto& p : library::readyPatterns())
    {
        if (p.kind != "chords") continue;
        INFO (p.name);
        std::map<Ticks, std::vector<int>> chords;
        for (auto& n : notesOf (p)) chords[n.start].push_back (n.pitch);
        std::erase_if (chords, [] (auto& c) { return c.second.size() < 2; });
        const std::vector<int>* before = nullptr;
        for (auto& [at, now] : chords)
        {
            if (before != nullptr)
                for (int pitch : now) { INFO (at); CHECK (std::ranges::any_of (*before, [&] (int b) { return std::abs (b - pitch) <= 5; })); }
            before = &now;
        }
    }
}

TEST_CASE ("in another key the steps of the scale stay the same", "[ready]")
{
    for (auto& p : library::readyPatterns())
        for (auto* to : { "F#m", "D", "A dorian", "G", "Bbm" })
        {
            if (p.kind == "drums") continue;
            INFO (p.name << " in " << to);
            const auto before = notesOf (p);
            auto notes = before;
            const auto key = *MusicalKey::parse (to);
            commands::moveToKey (notes, *MusicalKey::parse (p.key), key);
            REQUIRE (notes.size() == before.size());
            for (std::size_t i = 0; i < notes.size(); ++i)
            {
                CHECK (key.contains (notes[i].pitch));
                CHECK (std::abs (notes[i].pitch - before[i].pitch) <= 8);
                if (i > 0 && notes[i].start > notes[i - 1].start) CHECK ((notes[i].pitch - notes[i - 1].pitch) * (before[i].pitch - before[i - 1].pitch) >= 0);
            }
        }

    std::vector<Note> same { { 0, 60 }, { 10, 63 } };
    commands::moveToKey (same, *MusicalKey::parse ("Cm"), *MusicalKey::parse ("C"));
    CHECK (same[1].pitch == 64);

    // The third stays a third where the scale has it.
    std::vector<Note> chord { { 0, 60 }, { 0, 63 }, { 0, 67 } };
    const auto pentatonic = MusicalKey::parse ("C major pentatonic");
    REQUIRE (pentatonic);
    commands::moveToKey (chord, *MusicalKey::parse ("Cm"), *pentatonic);
    CHECK (chord[1].pitch == 64);
}

TEST_CASE_METHOD (SessionFixture, "a ready pattern brings its own track, key, name and swing", "[ready]")
{
    run ("song.key = 'F#m'; pattern.use('Hip Hop Beat', at=1, len=8bar); pattern.use('Hip Hop Bass Line', at=1, len=8bar)");
    CHECK (contains (get ("t1"), "sound=\"Corner Store Kit\""));
    CHECK (contains (get ("t2"), "sound=\"Round Bass\""));
    CHECK (contains (get ("pat1"), "Hip Hop Beat"));
    CHECK (contains (get ("pat1.swing"), "34%"));
    CHECK (contains (get ("pat1.notes"), "snare(v110): 2 4"));
    CHECK (contains (get ("c1"), "8"));
    const auto notes = patterns::notesIn (session.project(), patterns::find (session.project(), 2)).at (2);
    CHECK (notes.front().pitch % 12 == 6);
}

TEST_CASE_METHOD (SessionFixture, "patterns in three and in six fill bars of their own length", "[ready]")
{
    CHECK (run ("pattern.use('House Beat', at=1)").notices.empty());
    const auto other = run ("pattern.use('Waltz Beat', at=5)");
    REQUIRE (other.notices.size() == 1);
    CHECK (contains (other.notices.front(), "is in 3/4"));
    run ("clip.delete(c1); clip.delete(c2); pattern.use('Blues Beat', at=1)");
    CHECK (contains (get ("song.meter"), "6/8"));
    CHECK (run ("pattern.use('Ballad Beat', at=9, len=4bar)").notices.empty());
    CHECK (contains (get ("pat4.notes"), "kick(v104): 1 2.25v82 | 1 3v84 3.5v78"));
    CHECK (patterns::placements (session.project()).back().length == 12 * beat);
    CHECK (contains (*commands::listReadyPatterns ("6/8, kind=drums"), "\"Ballad Beat\" drums, basic, 2 bars, 6/8, 84 bpm"));
}

TEST_CASE_METHOD (SessionFixture, "a beat spreads over a group of drums, and one drum takes its part", "[ready]")
{
    run ("k = track.add('Kick'); device.add(k, 'drum'); c = track.add('Clap'); cd = device.add(c, 'drum'); cd.model = 'Clap'\n"
         "h = track.add('Hat closed'); hd = device.add(h, 'drum'); hd.model = 'Closed hat'; o = track.add('Hat open'); od = device.add(o, 'drum'); od.model = 'Open hat'; g = track.group('Beat', [k, c, h, o])");
    const auto done = run ("pattern.use('House Beat', at=1, on=t5)");
    const auto text = get ("pat1.notes");
    INFO (text);
    CHECK (contains (text, "Kick(v112): 1..4/1 | %"));
    CHECK (contains (text, "Clap"));
    CHECK (contains (text, "\"Hat open\""));
    REQUIRE (done.notices.size() == 1);
    CHECK (contains (done.notices.front(), "shaker"));

    run ("pattern.use('Trap Beat', at=9, on=t1)");
    CHECK (contains (get ("pat2.notes"), "1 2.75 4 | 1.5 2.75 3.75"));
}

TEST_CASE_METHOD (SessionFixture, "ready patterns refuse what they don't fit, and are listed by words", "[ready]")
{
    run ("b = sound.add('Pure Sub'); k = sound.add('Dry Funk Kit'); e = track.add('New')");
    CHECK (contains (errorFrom ("pattern.use('Trap Beat', on=t1)"), "plays no drums"));
    CHECK (contains (errorFrom ("pattern.use('Trap Melody', on=t2)"), "plays drums"));
    CHECK (contains (errorFrom ("pattern.use('Trap Thing')"), "Trap Beat") == false);
    CHECK (contains (errorFrom ("pattern.use('Trap')"), "Trap Beat"));
    run ("pattern.use('Trap Melody', on=t3, at=5)");
    CHECK (contains (get ("t3"), "sound=\"Glass Bell\""));

    const auto list = commands::listReadyPatterns ("'uk drill', kind=drums");
    REQUIRE (list);
    CHECK (contains (*list, "\"Drill Beat\" drums, basic, 2 bars, 142 bpm"));
    CHECK (contains (*commands::listReadyPatterns ("trap bass"), "chords Cm Cm Ab Gm"));
    CHECK_FALSE (commands::listReadyPatterns ("qqxyz"));
    CHECK (contains (get ("ready('r&b', kind=melody)"), "RnB Melody"));
}

TEST_CASE_METHOD (SessionFixture, "each single drum gets its own part of a beat", "[ready]")
{
    run ("a = track.add('Clap'); ad = device.add(a, 'drum'); ad.model = 'Clap'; b = track.add('Hat open'); bd = device.add(b, 'drum'); bd.model = 'Open hat'; e = track.add('Tom'); ed = device.add(e, 'drum'); ed.model = 'Tom'");
    run ("pattern.use('Trap Beat', on=t1); pattern.use('House Beat', on=t2); pattern.use('Pop Fill', on=t3)");
    CHECK (contains (get ("pat1.notes"), "(v112): 3 | %"));
    CHECK (contains (get ("pat2.notes"), "1.5..4.5/1"));
    CHECK_FALSE (get ("pat3.notes").empty());
}

TEST_CASE_METHOD (SessionFixture, "a fill takes the place of the beat", "[ready]")
{
    run ("k = sound.add('Dry Funk Kit'); pattern.use('Funk Beat', at=1, len=8bar, on=k); pattern.use('Funk Fill', at=4, on=k)");
    std::vector<std::pair<Ticks, Ticks>> places;
    for (auto& c : patterns::placements (session.project())) places.push_back ({ c.start / bar, c.length / bar });
    std::ranges::sort (places);
    CHECK (places == std::vector<std::pair<Ticks, Ticks>> { { 0, 3 }, { 3, 1 }, { 4, 4 } });
    REQUIRE (session.undo());
}

TEST_CASE_METHOD (SessionFixture, "kits in a group play by their keys, and take what no other track has", "[ready]")
{
    run ("a = sound.add('Dry Funk Kit', name='Kick'); b = sound.add('Dry Funk Kit', name='Snare'); track.group('Drums', [a, b])");
    run ("pattern.use('Hip Hop Beat', on=t3)");
    const auto notes = patterns::notesIn (session.project(), patterns::find (session.project(), 1));
    CHECK (std::ranges::any_of (notes.at (2), [] (auto& n) { return n.pitch == 38; }));
    CHECK (std::ranges::any_of (notes.at (1), [] (auto& n) { return n.pitch == 42; }));
}

TEST_CASE_METHOD (SessionFixture, "what a ready pattern can't follow is said", "[ready]")
{
    run ("song.meter = '3/4'");
    CHECK (contains (run ("pattern.use('House Beat')").notices.at (0), "4/4"));
    run ("song.meter = '4/4'");
    session.project().edit().state.getChildWithName (ids::project).setProperty ("key", "C pentatonic", nullptr);     // as an older project can have it
    CHECK (contains (run ("pattern.use('House Melody')").notices.at (0), "stays in Cm"));
}
