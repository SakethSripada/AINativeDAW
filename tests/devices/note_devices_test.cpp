#include "commands/PresetSound.h"
#include "commands/SessionFixture.h"
#include "library/Presets.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct Fixture : test::SessionFixture
{
    struct Heard
    {
        int sample = 0, pitch = 0;
        auto operator<=> (const Heard&) const = default;
    };

    Fixture()
    {
        run ("t = track.add('Keys')");
        auto* track = session.project().track (1);
        track->pluginList.insertPlugin (session.project().edit().getPluginCache().createNewPlugin (test::NoteProbe::xmlTypeName, {}), 0, nullptr);
    }

    /** What a plugin behind the note effects gets. */
    std::vector<Heard> heard (int blockSize = 512)
    {
        test::NoteProbe::events.clear();
        std::vector<Heard> notes;
        for (auto& e : render (session.project(), { .blockSize = blockSize, .sampleRate = 48000 })) notes.push_back ({ juce::roundToInt (e.seconds * 48000), e.pitch });
        std::sort (notes.begin(), notes.end());
        return notes;
    }
};

std::vector<int> pitches (const std::vector<Fixture::Heard>& notes)
{
    std::vector<int> list;
    for (auto& n : notes) list.push_back (n.pitch);
    return list;
}
}

TEST_CASE_METHOD (Fixture, "an arpeggiator plays a clip's chord on the grid, in blocks of any size", "[devices][noteeffect]")
{
    run ("clip.add(t1, at=1, len=2bar, notes='[C4 E4 G4]@1:4'); a = device.add(t1, 'arp')");
    const auto notes = heard();
    REQUIRE (notes.size() == 32);
    for (int i = 0; i < 32; ++i)
    {
        CHECK (std::abs (notes[(std::size_t) i].sample - i * 6000) <= 1);
        CHECK (notes[(std::size_t) i].pitch == std::array { 60, 64, 67 }[(std::size_t) (i % 16 % 3)]);
    }

    for (int size : { 64, 441, 2048 }) CHECK (heard (size) == notes);

    // Twice as fast from the second bar on. No step comes late or twice.
    run ("automation.set(d1.rate, '1=1/16_ 2=1/32')");
    const auto moved = heard (64);
    REQUIRE (moved.size() == 16 + 32);
    for (int i = 0; i < 32; ++i) CHECK (std::abs (moved[(std::size_t) i + 16].sample - 96000 - i * 3000) <= 1);
}

TEST_CASE_METHOD (Fixture, "note effects follow the key of the song", "[devices][noteeffect]")
{
    run ("clip.add(t1, at=1, notes='C4@1:1 C#4@2:1 F#4@3:1'); d = device.add(t1, 'scale'); d.root = C; d.scale = Major");
    CHECK (pitches (heard()) == std::vector { 60, 60, 65 });
    run ("song.key = 'E major'");
    CHECK (pitches (heard()) == std::vector { 59, 61, 66 });
    run ("song.key = 'C lydian'");
    CHECK (pitches (heard()) == std::vector { 60, 60, 66 });
    run ("d1.follow = off");
    CHECK (pitches (heard()) == std::vector { 60, 60, 65 });
    run ("d1.follow = on; song.key = ''");
    CHECK (pitches (heard()) == std::vector { 60, 60, 65 });
}

TEST_CASE_METHOD (Fixture, "what a note effect plays can be written as notes", "[devices][noteeffect]")
{
    run ("clip.add(t1, at=1, len=2bar, notes='[C4 Eb4 G4]@1:2 F4@3:1.5'); a = device.add(t1, 'chord'); b = device.add(t1, 'arp'); b.gate = 50%; b.velocity = Rising\n"
         "e = device.add(t1, 'noteecho'); e.repeats = 2");
    CHECK (contains (errorFrom ("device.printNotes(d9)"), "d9"));

    SECTION ("the song sounds the same") {}
    SECTION ("also with swing")     { run ("song.swing = 60"); }
    SECTION ("also with a groove")  { run ("pat1.groove = '0/110 20/60 -10 15/80'"); }

    // Notes that sound together may be written in another order.
    const auto byPitch = [] (std::vector<Heard> notes) { std::ranges::stable_sort (notes, {}, &Heard::pitch); return notes; };
    const auto before = byPitch (heard());
    const auto written = get ("pat1.notes");
    REQUIRE (before.size() > 20);
    const auto notices = run ("device.printNotes(d2)").notices;
    CHECK (std::ranges::find (notices, "the notes have it now, so d1 and d2 are switched off") != notices.end());
    CHECK (contains (get ("d2"), "d2 arp on=t1 active=off "));
    CHECK (contains (get ("t1"), "d2 Arpeggiator (off) >"));
    CHECK_FALSE (contains (get ("pat1.notes"), "u102"));
    CHECK (get ("d1.active") == "d1.active=off");
    CHECK (get ("d2.active") == "d2.active=off");
    CHECK (get ("d3.active") == "d3.active=on");
    CHECK (get ("pat1.notes") != written);

    const auto after = byPitch (heard());
    REQUIRE (after.size() == before.size());
    for (std::size_t i = 0; i < after.size(); ++i)
    {
        CHECK (std::abs (after[i].sample - before[i].sample) <= 7);         // a tick has 6.25 samples
        CHECK (after[i].pitch == before[i].pitch);
    }

    CHECK (contains (errorFrom ("device.printNotes(d2)"), "is switched off"));
    REQUIRE (session.undo());
    CHECK (get ("pat1.notes") == written);
    CHECK (byPitch (heard()) == before);
}

TEST_CASE_METHOD (Fixture, "a chain preset can start with note effects", "[devices][noteeffect][presets]")
{
    const std::string text = "chain\ncategory = pluck arp\ncharacter = plucky\ngenres = trap\n[scale]\ntranspose = 1\n[arp]\npattern = x x x^ -\n[wavetable]\nosc1.position = 50%\n[utility]\ngain = -3dB\n";
    const auto preset = *presets::parse ("Note chain", juce::String (text));
    CHECK (problemsOf (preset) == std::vector<std::string>());

    auto sound = PresetSound::create (preset);
    REQUIRE (sound);
    CHECK (sound->isInstrument());
    CHECK_FALSE (sound->isForNotes());
    const Phrase phrase { { { 0, 1.9, 60 }, { 0, 1.9, 64 } }, 2.5 };
    const auto starts = std::ranges::count (sound->notesOf (phrase), dsp::NoteEvent::Type::on, &dsp::NoteEvent::type);
    CHECK (starts == 12);
    const auto audio = sound->play (phrase);
    CHECK (*std::ranges::max_element (audio.left) > 0.01f);

    // Notes alone are played on something.
    auto notes = PresetSound::create (*presets::parse ("Notes", "device = arp\ncategory = notes arp\ncharacter = plucky\n"));
    REQUIRE (notes);
    CHECK (notes->isForNotes());
    CHECK_FALSE (notes->isInstrument());
    const auto played = notes->play (phrase);
    CHECK (*std::ranges::max_element (played.left) > 0.01f);

    const auto problems = [] (const char* chain) { return problemsOf (*presets::parse ("x", "chain\ncategory = pluck arp\n" + juce::String (chain))); };
    CHECK (contains (problems ("[utility]\n[arp]\n").at (0), "arp is a note effect behind another device"));
    CHECK (contains (problems ("[utility]\n[wavetable]\n").at (0), "wavetable is an instrument behind another device"));
    CHECK (contains (problemsOf (*presets::parse ("x", "device = arp\npattern = nonsense\n")).at (0), "arp.pattern"));
}

TEST_CASE_METHOD (Fixture, "a chain with note effects is saved and loaded in its order", "[devices][noteeffect][presets]")
{
    run ("u = track.add('Two'); a = device.add(u, 'arp'); s = device.add(u, 'wavetable'); r = device.add(u, 'reverb'); a.pattern = 'x - x^'; a.octaves = 3\n"
         "preset.save([a, s, r], 'Arp chain test', category='pluck arp')");

    // Behind a note effect that is there already, and in front of an effect.
    run ("v = track.add('Three'); device.add(v, 'utility'); h = device.add(v, 'humanise'); n = device.add(v, 'arp', preset='Arp chain test')");
    std::string order;
    for (auto* d : session.project().devicesOn ({ Kind::track, 3 })) order += d->getName().toStdString() + ", ";
    CHECK (order == "Humanise, Arpeggiator, Wavetable, Reverb, Utility, ");
    CHECK (get ("d6.pattern") == "d6.pattern=\"x - x^\"");
    CHECK (get ("d6.octaves") == "d6.octaves=3");

    // Loaded again, the devices it brought are replaced and not doubled.
    run ("preset.load(d6, 'Arp chain test')");
    CHECK (session.project().devicesOn ({ Kind::track, 3 }).size() == 5);
    REQUIRE (session.undo());
}
