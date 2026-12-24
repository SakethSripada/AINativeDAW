#include "NoteEffectTests.h"
#include "dsp/devices/arp/ArpDevice.h"
#include "dsp/control/TempoSync.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <ctime>
#include <set>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Type = NoteEvent::Type;
using Pitches = std::vector<int>;

namespace
{
std::unique_ptr<Processor> make()   { return std::make_unique<ArpDevice>(); }

/** C E G and a B pressed in another order, held for some samples. */
std::vector<NoteEvent> chord (int length = 96000, int start = 0)
{
    return { on (start, 1, 64), on (start, 2, 60), on (start, 3, 67), off (start + length, 1), off (start + length, 2), off (start + length, 3) };
}

void write (Processor& device, std::string_view pattern)
{
    const auto result = device.prepareData (0, pattern);
    INFO (result.error);
    REQUIRE (result.data != nullptr);
    device.setData (0, result.data);
}

Pitches played (Processor& device, std::size_t count, const Playing& how = {})
{
    device.reset();
    auto pitches = pitchesOf (notesFrom (device, chord(), 96000, how));
    pitches.resize (std::min (count, pitches.size()));
    return pitches;
}
}

TEST_CASE ("the arpeggiator passes the common checks", "[dsp][notes][arp]")
{
    checkCommon (make);
    checkNoteEffect (make);
}

TEST_CASE ("an arpeggio plays its keys in the chosen order", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    const auto order = [&] (int which) { set (*device, "order", (float) which); };

    CHECK (played (*device, 6) == Pitches { 60, 64, 67, 60, 64, 67 });
    order (1);
    CHECK (played (*device, 6) == Pitches { 67, 64, 60, 67, 64, 60 });
    order (2);
    CHECK (played (*device, 8) == Pitches { 60, 64, 67, 64, 60, 64, 67, 64 });
    order (3);
    CHECK (played (*device, 8) == Pitches { 67, 64, 60, 64, 67, 64, 60, 64 });
    order (4);
    CHECK (played (*device, 6) == Pitches { 64, 60, 67, 64, 60, 67 });
    set (*device, "octaves", 2);
    order (0);
    CHECK (played (*device, 7) == Pitches { 60, 64, 67, 72, 76, 79, 60 });
    order (5);
    CHECK (played (*device, 7) == Pitches { 60, 79, 64, 76, 67, 72, 60 });
    order (6);
    CHECK (played (*device, 7) == Pitches { 72, 67, 76, 64, 79, 60, 72 });

    // Every note once before any comes again, and none twice in a row.
    order (8);
    const auto shuffled = played (*device, 16);
    CHECK (std::set (shuffled.begin(), shuffled.begin() + 6).size() == 6);
    CHECK (std::set (shuffled.begin() + 6, shuffled.begin() + 12).size() == 6);
    CHECK (std::adjacent_find (shuffled.begin(), shuffled.end()) == shuffled.end());

    order (7);
    const auto random = played (*device, 16);
    CHECK (std::set (random.begin(), random.end()).size() > 3);
    CHECK (random != shuffled);
    CHECK (played (*device, 16) == random);

    order (9);
    const Pitches ladder { 60, 64, 67, 72, 76, 79 };
    const auto walk = played (*device, 16);
    for (std::size_t i = 1; i < walk.size(); ++i)
        CHECK (std::abs (std::ranges::find (ladder, walk[i]) - std::ranges::find (ladder, walk[i - 1])) == 1);
}

TEST_CASE ("arpeggio steps lie on the song's grid", "[dsp][notes][arp]")
{
    // A chord that comes in the middle of a step waits for the next one.
    auto device = prepared (make);
    const auto out = notesFrom (*device, chord (50000, 4000), 96000, { .startBeat = 8 });
    const auto starts = startsOf (out);
    REQUIRE (starts.size() == 8);
    for (std::size_t i = 0; i < starts.size(); ++i) CHECK (std::abs (starts[i] - ((int) i + 1) * 6000) <= 1);
    CHECK (std::abs (out[1].sampleOffset - out[0].sampleOffset - 4800) <= 1);
    CHECK (soundingAfter (out).empty());

    // One that is only a little late doesn't.
    device->reset();
    CHECK (startsOf (notesFrom (*device, chord (50000, 900), 96000, { .startBeat = 8 })).front() == 901);

    // At tempos and rates where a step isn't a whole number of samples.
    for (double tempo : { 93.0, 141.7 })
    {
        for (int rate : { 0, 6, 7, 10 })
        {
            set (*device, "rate", (float) rate);
            device->reset();
            const double step = noteLengthBeats (rate) * 60.0 * 48000.0 / tempo;
            const auto times = startsOf (notesFrom (*device, chord (480000), 480000, { .blockSize = 333, .tempo = [=] (double) { return tempo; } }));
            REQUIRE (times.size() >= (std::size_t) (480000 / step));

            // The first sample after the line, also when the line lies on a sample as far as numbers can tell.
            for (std::size_t i = 0; i < times.size(); ++i)
            {
                const double late = times[i] - (double) i * step;
                CHECK (late > 0.0);
                CHECK (late < 1.001);
            }
        }
    }
}

TEST_CASE ("an automated arpeggiator stays on time", "[dsp][notes][arp]")
{
    // The rate moves all the time and the tempo with it; every note still starts on a line of the grid.
    auto device = prepared (make);
    const auto rateAt = [] (double beat) { constexpr int rates[] { 7, 4, 10, 6, 1, 13 }; return rates[(std::size_t) (beat * 1.7) % 6]; };
    std::vector<std::pair<double, double>> blocks;                      // beat and tempo at the start of each
    const int size = 64;

    Playing how { .blockSize = size };
    how.tempo = [] (double beat) { return 100.0 + 40.0 * std::sin (beat); };
    how.move = [&] (Processor& d, double beat) { set (d, "rate", (float) rateAt (beat)); blocks.push_back ({ beat, how.tempo (beat) }); };
    const auto starts = startsOf (notesFrom (*device, chord (960000), 960000, how));
    REQUIRE (starts.size() > 100);

    for (int start : starts)
    {
        const auto [beat, tempo] = blocks[(std::size_t) (start / size)];
        const double perSample = tempo / (60.0 * 48000.0), at = beat + (start % size) * perSample, step = noteLengthBeats (rateAt (beat));
        const double off = at - std::floor (at / step + 1e-6) * step;

        // Up to a sample late, or at the start of a block where the last one's tempo was a little different.
        CHECK (off <= perSample * (start % size == 0 ? 3.0 : 1.01));
    }
}

TEST_CASE ("arpeggios swing", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    set (*device, "swing", 50);
    const auto starts = startsOf (notesFrom (*device, chord(), 96000));
    REQUIRE (starts.size() == 16);
    for (std::size_t i = 0; i < 16; ++i) CHECK (std::abs (starts[i] - (int) i * 6000 - (i % 2 != 0 ? 1500 : 0)) <= 1);
}

TEST_CASE ("the pattern of an arpeggio", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    write (*device, "x - x _ c 1^ 5!50 x*3");
    const auto out = notesFrom (*device, chord(), 48000);
    CHECK (pitchesOf (out) == Pitches { 60, 64, 60, 64, 67, 72, 76, 67, 67, 67 });

    const auto starts = startsOf (out);
    CHECK (std::abs (starts[1] - 12000) <= 1);
    CHECK (std::abs (starts[2] - 24000) <= 1);
    CHECK (std::abs (starts[8] - 44000) <= 1);
    CHECK (std::abs (starts[9] - 46000) <= 1);

    // The tied note lasts for its own step and most of the next.
    const auto tied = std::ranges::find_if (out, [] (auto& e) { return e.type == Type::on && e.pitch == 64; });
    const auto end = std::ranges::find_if (out, [&] (auto& e) { return e.type == Type::off && e.noteId == tied->noteId; });
    CHECK (std::abs (end->sampleOffset - tied->sampleOffset - 10800) <= 1);
    CHECK (std::ranges::find_if (out, [] (auto& e) { return e.pitch == 76 && e.type == Type::on; })->velocity == 0.4f);

    write (*device, "x?50");
    set (*device, "rate", 0);
    device->reset();
    const auto some = pitchesOf (notesFrom (*device, chord (960000), 960000)).size();
    CHECK (some > 380);
    CHECK (some < 580);
}

TEST_CASE ("arpeggio patterns as text", "[dsp][notes][arp]")
{
    for (const char* text : { "x", "x x - 1^ _ x!60 c*3 x?50", "16vv!200*8?1 -" })
    {
        const auto result = arp::parsePattern (text);
        REQUIRE (result.data != nullptr);
        const auto& p = static_cast<const arp::Pattern&> (*result.data);
        CHECK (arp::printPattern (std::span (p.steps).first ((std::size_t) p.size)) == text);
    }

    CHECK (arp::parsePattern ("q").error.find ("'q' is not a step") == 0);
    for (const char* wrong : { "0", "17", "x^^^^", "x*9", "x?0", "-!50", "x+", "x!201" }) CHECK (arp::parsePattern (wrong).data == nullptr);
    std::string tooLong;
    for (int i = 0; i < 33; ++i) tooLong += "x ";
    CHECK (arp::parsePattern (tooLong).error == "a pattern has up to 32 steps");
}

TEST_CASE ("hold keeps the arpeggio going until the next chord", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    set (*device, "hold", 1);
    const std::vector events { on (0, 1, 60), on (0, 2, 64), off (3000, 1), off (3000, 2), on (24000, 3, 70), off (25000, 3) };
    CHECK (pitchesOf (notesFrom (*device, events, 47000)) == Pitches { 60, 64, 60, 64, 70, 70, 70, 70 });
    set (*device, "hold", 0);
    const auto after = notesFrom (*device, {}, 48000, { .startBeat = 47000 / 24000.0 });
    CHECK (pitchesOf (after).empty());
    CHECK (soundingAfter (after).empty());
}

TEST_CASE ("where the pattern starts again", "[dsp][notes][arp]")
{
    // Two chords, the second three steps after the first.
    auto device = prepared (make);
    const std::vector events { on (0, 1, 60), on (0, 2, 64), off (18000, 1), off (18000, 2), on (18000, 3, 60), on (18000, 4, 64), off (36000, 3), off (36000, 4) };
    CHECK (pitchesOf (notesFrom (*device, events, 48000)) == Pitches { 60, 64, 60, 60, 64, 60 });
    set (*device, "restart", 1);
    device->reset();
    CHECK (pitchesOf (notesFrom (*device, events, 48000)) == Pitches { 60, 64, 60, 64, 60, 64 });
    device->reset();
    CHECK (pitchesOf (notesFrom (*device, events, 48000, { .startBeat = 0.25 })) == Pitches { 64, 60, 64, 60, 64, 60 });
}

TEST_CASE ("without a running song the first key starts the arpeggio", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    const auto starts = startsOf (notesFrom (*device, chord (48000, 1234), 60000, { .isPlaying = false }));
    REQUIRE (starts.size() == 8);
    for (std::size_t i = 0; i < 8; ++i) CHECK (std::abs (starts[i] - 1234 - (int) i * 6000) <= 1);

    // Free of the song also while it plays.
    set (*device, "free", 1);
    set (*device, "speed", 10);
    device->reset();
    const auto free = startsOf (notesFrom (*device, chord (48000, 1234), 60000));
    REQUIRE (free.size() == 10);
    for (std::size_t i = 0; i < 10; ++i) CHECK (std::abs (free[i] - 1234 - (int) i * 4800) <= 1);
}

TEST_CASE ("rising and falling arpeggios", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    const auto loudness = [&] (float mode)
    {
        set (*device, "velocity", mode);
        set (*device, "loudness", 50);
        device->reset();
        std::vector<float> result;
        for (auto& e : notesFrom (*device, chord(), 18000)) if (e.type == Type::on) result.push_back (e.velocity);
        return result;
    };

    CHECK (loudness (1) == std::vector { 0.5f, 0.5f, 0.5f });
    const auto up = loudness (2), down = loudness (3);
    CHECK (up.front() < up.back());
    CHECK (up.back() == 0.8f);
    CHECK (down.front() == 0.8f);
    CHECK (down.front() > down.back());
}

TEST_CASE ("an arpeggiator costs next to nothing", "[dsp][notes][arp]")
{
    auto device = prepared (make);
    set (*device, "rate", 0);
    set (*device, "octaves", 5);
    const auto events = chord (48000 * 60);
    std::array<NoteEvent, 1024> room;
    const auto start = std::clock();

    for (int i = 0; i < 48000 * 60 / 512; ++i)
    {
        Block block { .numSamples = 512, .events = std::span (events).first (i == 0 ? 3 : 0) };
        block.transport = { 120.0, i * 512 / 24000.0, true };
        NoteOutput output (room);
        device->processNotes (block, output);
    }

    const double percent = (double) (std::clock() - start) / CLOCKS_PER_SEC / 60.0 * 100.0;
    INFO ("percent of one core " << percent);
    CHECK (percent < 0.05);
}
