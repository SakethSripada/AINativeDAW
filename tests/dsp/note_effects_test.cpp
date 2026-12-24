#include "NoteEffectTests.h"
#include "dsp/core/MusicalScale.h"
#include "dsp/devices/chord/ChordDevice.h"
#include "dsp/devices/humanise/HumaniseDevice.h"
#include "dsp/devices/noteecho/NoteEchoDevice.h"
#include "dsp/devices/scale/ScaleDevice.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <numeric>
#include <set>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;
using Type = NoteEvent::Type;
using Pitches = std::vector<int>;

namespace
{
template <class Device>
std::unique_ptr<Processor> make()   { return std::make_unique<Device>(); }

constexpr std::uint16_t majorNotes = 0b101010110101;

/** What one key plays, held for a quarter of a second. */
Pitches chordOf (Processor& device, float key, const Playing& how = {})
{
    device.reset();
    return pitchesOf (notesFrom (device, std::vector { on (0, 1, key), off (12000, 1) }, 48000, how));
}
}

TEST_CASE ("note effects pass the common checks", "[dsp][notes]")
{
    for (auto& create : { make<ChordDevice>, make<ScaleDevice>, make<HumaniseDevice>, make<NoteEchoDevice> })
    {
        INFO (create()->id());
        checkCommon (create);
        checkNoteEffect (create);
    }
}

TEST_CASE ("the names of scales and chords fit the shared tables", "[dsp][notes][scales]")
{
    REQUIRE (keysetting::scaleNames.size() == musicalScales().size());
    for (std::size_t i = 0; i < musicalScales().size(); ++i) CHECK (keysetting::scaleNames[i] == musicalScales()[i].name);

    const ChordDevice chord;
    const auto names = chord.parameters()[ChordDevice::type].choices;
    REQUIRE (names.size() == chordShapes().size() + 1);
    for (std::size_t i = 0; i < chordShapes().size(); ++i) CHECK (names[i + 1] == chordShapes()[i].name);
}

TEST_CASE ("chord builds chords", "[dsp][notes][chord]")
{
    auto device = prepared (make<ChordDevice>);
    const auto choose = [&] (std::string_view name)
    {
        const auto names = device->parameters()[ChordDevice::type].choices;
        set (*device, "type", (float) (std::ranges::find (names, name) - names.begin()));
    };

    CHECK (chordOf (*device, 60) == Pitches { 60, 64, 67 });
    choose ("Minor Seventh");
    CHECK (chordOf (*device, 57) == Pitches { 57, 60, 64, 67 });
    set (*device, "inversion", 1);
    CHECK (chordOf (*device, 57) == Pitches { 60, 64, 67, 69 });
    set (*device, "inversion", -1);
    CHECK (chordOf (*device, 57) == Pitches { 55, 57, 60, 64 });
    set (*device, "inversion", 0);
    choose ("Major");
    set (*device, "spread", 1);
    CHECK (chordOf (*device, 60) == Pitches { 60, 76, 79 });
    set (*device, "spread", 0);

    choose ("Own Notes");
    CHECK (chordOf (*device, 60) == Pitches { 60 });
    set (*device, "note1", 12);
    set (*device, "note2", -5);
    CHECK (chordOf (*device, 60) == Pitches { 55, 60, 72 });

    // In C major, from the song or the device's own setting.
    choose ("Major");
    set (*device, "inKey", 1);
    const Playing inC { .keyRoot = 0, .keyNotes = majorNotes };
    CHECK (chordOf (*device, 62, inC) == Pitches { 62, 65, 69 });
    CHECK (chordOf (*device, 71, inC) == Pitches { 71, 74, 77 });
    CHECK (chordOf (*device, 61, inC) == Pitches { 60, 64, 67 });
    set (*device, "scale", 0);
    set (*device, "root", 7);
    CHECK (chordOf (*device, 71) == Pitches { 71, 74, 78 });
}

TEST_CASE ("a strum takes its time and every note as long as the key", "[dsp][notes][chord]")
{
    auto device = prepared (make<ChordDevice>);
    set (*device, "strum", 100);
    set (*device, "tilt", 50);
    const std::vector events { on (100, 1, 60), off (1100, 1) };
    auto out = notesFrom (*device, events, 48000);
    CHECK (startsOf (out) == Pitches { 100, 2500, 4900 });
    CHECK (pitchesOf (out) == Pitches { 60, 64, 67 });
    CHECK (out[0].velocity == Approx (0.4f));
    CHECK (out.back().sampleOffset == 5900);
    CHECK (soundingAfter (out).empty());

    set (*device, "direction", 1);
    device->reset();
    CHECK (pitchesOf (notesFrom (*device, events, 48000)) == Pitches { 67, 64, 60 });

    set (*device, "direction", 2);
    device->reset();
    const std::vector twice { on (0, 1, 60), off (100, 1), on (20000, 2, 60), off (20100, 2) };
    CHECK (pitchesOf (notesFrom (*device, twice, 48000)) == Pitches { 60, 64, 67, 67, 64, 60 });
}

TEST_CASE ("chords that share a note let it sound until both are let go", "[dsp][notes][chord]")
{
    auto device = prepared (make<ChordDevice>);
    // C major has the G that G major starts on.
    const auto out = notesFrom (*device, std::vector { on (0, 1, 60), on (100, 2, 67), off (200, 1), off (900, 2) }, 2000);
    CHECK (pitchesOf (out) == Pitches { 60, 64, 67, 71, 74 });

    const auto g = std::ranges::find_if (out, [] (auto& e) { return e.type == Type::on && e.pitch == 67; });
    const auto end = std::ranges::find_if (out, [&] (auto& e) { return e.type == Type::off && e.noteId == g->noteId; });
    REQUIRE (end != out.end());
    CHECK (end->sampleOffset == 900);
    CHECK (soundingAfter (out).empty());
}

TEST_CASE ("slides and bends move the whole chord", "[dsp][notes][chord]")
{
    auto device = prepared (make<ChordDevice>);
    const auto out = notesFrom (*device, std::vector { on (0, 1, 60), { Type::slide, 50, 1, 62 }, { Type::noteBend, 60, 1 }, { Type::wheel, 70, 0 }, off (900, 1) }, 2000);
    Pitches slides;
    for (auto& e : out) if (e.type == Type::slide) slides.push_back ((int) e.pitch);
    CHECK (slides == Pitches { 62, 66, 69 });
    CHECK (std::ranges::count (out, Type::noteBend, &NoteEvent::type) == 3);
    CHECK (std::ranges::count (out, Type::wheel, &NoteEvent::type) == 1);
}

TEST_CASE ("scale keeps notes in the key", "[dsp][notes][scale]")
{
    auto device = prepared (make<ScaleDevice>);
    const Playing inC { .keyNotes = majorNotes };
    const auto walk = [&] (const Playing& how)
    {
        std::vector<NoteEvent> events;
        for (int i = 0; i < 12; ++i) { events.push_back (on (i * 100, i + 1, 60.0f + (float) i)); events.push_back (off (i * 100 + 50, i + 1)); }
        device->reset();
        const auto out = notesFrom (*device, events, 2000, how);
        CHECK (soundingAfter (out).empty());
        return pitchesOf (out);
    };

    CHECK (walk (inC) == Pitches { 60, 60, 62, 62, 64, 65, 65, 67, 67, 69, 69, 71 });
    set (*device, "mode", 1);
    CHECK (walk (inC) == Pitches { 60, 62, 62, 64, 64, 65, 67, 67, 69, 69, 71, 71 });
    set (*device, "mode", 2);
    CHECK (walk (inC) == Pitches { 60, 60, 62, 62, 64, 65, 65, 67, 67, 69, 69, 71 });
    set (*device, "mode", 3);
    CHECK (walk (inC) == Pitches { 60, 62, 64, 65, 67, 69, 71 });

    // Its own key when the song has none, or when it is told to.
    set (*device, "scale", 10);
    CHECK (walk ({}) == Pitches { 60, 63, 65, 67, 70 });
    set (*device, "follow", 0);
    CHECK (walk (inC) == Pitches { 60, 63, 65, 67, 70 });
    set (*device, "follow", 1);
    set (*device, "transpose", 2);
    CHECK (walk (inC) == Pitches { 64, 65, 67, 69, 71, 72, 74 });
}

TEST_CASE ("note echo repeats in time and gets softer", "[dsp][notes][noteecho]")
{
    auto device = prepared (make<NoteEchoDevice>);
    set (*device, "velocity", 50);
    set (*device, "pitch", 12);
    const std::vector events { on (10, 1, 60, 0.8f), off (2010, 1) };
    const auto out = notesFrom (*device, events, 96000);
    CHECK (startsOf (out) == Pitches { 10, 12010, 24010, 36010 });
    CHECK (pitchesOf (out) == Pitches { 60, 72, 84, 96 });
    CHECK (out[2].velocity == Approx (0.4f));
    CHECK (out[4].velocity == Approx (0.2f));
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) CHECK (out[i + 1].sampleOffset - out[i].sampleOffset == 2000);

    set (*device, "length", 50);
    device->reset();
    const auto shorter = notesFrom (*device, events, 96000);
    CHECK (shorter[1].sampleOffset == 2010);
    CHECK (shorter[3].sampleOffset == 13010);

    // It stops where the keyboard does, and follows the key if it should.
    set (*device, "pitch", 1);
    set (*device, "inKey", 1);
    device->reset();
    CHECK (pitchesOf (notesFrom (*device, events, 96000, { .keyNotes = majorNotes })) == Pitches { 60, 60, 62, 62 });
    set (*device, "pitch", 12);
    CHECK (chordOf (*device, 110) == Pitches { 110, 122 });
}

TEST_CASE ("a repeat at the pitch of a held note strikes it again", "[dsp][notes][noteecho]")
{
    auto device = prepared (make<NoteEchoDevice>);
    set (*device, "repeats", 1);
    const auto out = notesFrom (*device, std::vector { on (0, 1, 60), off (30000, 1) }, 96000);
    REQUIRE (out.size() == 4);
    CHECK (out[1].type == Type::off);
    CHECK (out[1].sampleOffset == 12000);
    CHECK (out[2].type == Type::on);
    CHECK (out[3].sampleOffset == 42000);
}

TEST_CASE ("humanise moves notes within its limits and always the same way", "[dsp][notes][humanise]")
{
    auto device = prepared (make<HumaniseDevice>);
    set (*device, "time", 20);
    set (*device, "velocity", 20);
    set (*device, "length", 30);

    std::vector<NoteEvent> events;
    for (int i = 0; i < 400; ++i) { events.push_back (on (i * 6000, i + 1, 60)); events.push_back (off (i * 6000 + 3000, i + 1)); }
    const auto out = notesFrom (*device, events, 400 * 6000 + 3000);
    const auto starts = startsOf (out);
    REQUIRE (starts.size() == 400);

    std::vector<double> late, loud;
    for (int i = 0; i < 400; ++i) late.push_back (starts[(std::size_t) i] - i * 6000);
    for (auto& e : out) if (e.type == Type::on) loud.push_back (e.velocity * 127.0);
    CHECK (*std::ranges::min_element (late) >= 0);
    CHECK (*std::ranges::max_element (late) <= 960);
    CHECK (*std::ranges::max_element (late) - *std::ranges::min_element (late) > 500);
    CHECK (std::accumulate (late.begin(), late.end(), 0.0) / 400 == Approx (480).margin (120));
    CHECK (*std::ranges::min_element (loud) >= 0.8 * 127 - 20.1);
    CHECK (*std::ranges::max_element (loud) <= 0.8 * 127 + 20.1);
    CHECK (std::set (loud.begin(), loud.end()).size() > 100);

    // The same place in the song sounds the same, wherever playback began.
    device->reset();
    std::vector<NoteEvent> later;
    for (auto e : events) if (e.sampleOffset >= 200 * 6000) { e.sampleOffset -= 200 * 6000; later.push_back (e); }
    const auto fromMiddle = startsOf (notesFrom (*device, later, 200 * 6000 + 3000, { .startBeat = 50 }));
    for (std::size_t i = 0; i < 200; ++i) CHECK (fromMiddle[i] + 200 * 6000 == starts[i + 200]);

    set (*device, "seed", 2);
    device->reset();
    CHECK (startsOf (notesFrom (*device, events, 400 * 6000 + 3000)) != starts);
}

TEST_CASE ("drift makes neighbours alike", "[dsp][notes][humanise]")
{
    const auto likeness = [] (double drift)
    {
        double sum = 0, squares = 0;
        for (int i = 0; i < 4000; ++i)
        {
            const double a = HumaniseDevice::lateness (1, i, 60, drift) - 0.5, b = HumaniseDevice::lateness (1, i + 1, 60, drift) - 0.5;
            sum += a * b;
            squares += a * a;
        }
        return sum / squares;
    };

    CHECK (std::abs (likeness (0)) < 0.05);
    CHECK (likeness (1) > 0.75);
    CHECK (likeness (0.5) > 0.1);
    CHECK (likeness (0.5) < likeness (1));
}

TEST_CASE ("chance leaves out as many notes as it says", "[dsp][notes][humanise]")
{
    auto device = prepared (make<HumaniseDevice>);
    set (*device, "chance", 30);
    std::vector<NoteEvent> events;
    for (int i = 0; i < 1000; ++i) { events.push_back (on (i * 6000, i + 1, 60)); events.push_back (off (i * 6000 + 3000, i + 1)); }
    const auto out = notesFrom (*device, events, 6000 * 1000);
    CHECK (std::abs ((int) pitchesOf (out).size() - 300) < 50);
    CHECK (soundingAfter (out).empty());
    set (*device, "chance", 0);
    device->reset();
    CHECK (notesFrom (*device, events, 6000 * 1000).empty());
}
