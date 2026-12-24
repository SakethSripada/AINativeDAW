#include "NoteEffectTests.h"
#include "../Allocations.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <random>
#include <set>

namespace daw::dsp::test
{
using Type = NoteEvent::Type;

NoteEvent on (int sample, std::int32_t id, float pitch, float velocity)     { return { Type::on, sample, id, pitch, velocity }; }
NoteEvent off (int sample, std::int32_t id)                                 { return { Type::off, sample, id }; }

std::vector<NoteEvent> notesFrom (Processor& device, std::span<const NoteEvent> events, int numSamples, const Playing& how)
{
    std::vector<NoteEvent> result, inBlock, room (4096);
    double beat = how.startBeat;

    for (int start = 0; start < numSamples; start += how.blockSize)
    {
        const int n = std::min (how.blockSize, numSamples - start);
        inBlock.clear();
        for (auto e : events)
            if (e.sampleOffset >= start && e.sampleOffset < start + n) { e.sampleOffset -= start; inBlock.push_back (e); }

        if (how.move) how.move (device, beat);
        Block block { .numSamples = n, .events = inBlock };
        block.transport = { how.tempo (beat), beat, how.isPlaying, how.keyRoot, how.keyNotes };
        NoteOutput output (room);
        device.processNotes (block, output);

        for (auto e : output.written()) { e.sampleOffset += start; result.push_back (e); }
        if (how.isPlaying) beat += n * block.transport.beatsPerMinute / (60.0 * 48000.0);
    }

    return result;
}

std::vector<int> pitchesOf (std::span<const NoteEvent> events)
{
    std::vector<int> pitches;
    for (auto& e : events) if (e.type == Type::on) pitches.push_back ((int) std::lround (e.pitch));
    return pitches;
}

std::vector<int> startsOf (std::span<const NoteEvent> events)
{
    std::vector<int> starts;
    for (auto& e : events) if (e.type == Type::on) starts.push_back (e.sampleOffset);
    return starts;
}

std::map<std::int32_t, float> soundingAfter (std::span<const NoteEvent> events)
{
    std::map<std::int32_t, float> sounding;

    for (auto& e : events)
    {
        if (e.type == Type::on) { CHECK_FALSE (sounding.contains (e.noteId)); sounding[e.noteId] = e.pitch; }
        if (e.type == Type::off) CHECK (sounding.erase (e.noteId) == 1);
        if (e.type == Type::allOff) sounding.clear();
    }

    return sounding;
}

namespace
{
/** Settings that make each effect do a lot. */
void randomise (Processor& device, std::mt19937& random)
{
    for (std::size_t i = 0; i < device.parameters().size(); ++i)
    {
        const auto& p = device.parameters()[i];
        if (p.id == "bypass" || p.id == "free") continue;
        const float value = std::uniform_real_distribution<float> (p.min, p.max) (random);
        device.setParameter (i, p.choices.empty() ? value : std::round (value));
    }
}

std::vector<NoteEvent> randomNotes (std::mt19937& random, int numSamples, int count)
{
    const auto pick = [&] (int low, int high) { return std::uniform_int_distribution (low, high) (random); };
    std::vector<int> times;
    for (int i = 0; i < count; ++i) times.push_back (pick (0, numSamples - 1));
    std::ranges::sort (times);

    std::vector<NoteEvent> events;
    std::vector<std::int32_t> held;
    std::int32_t nextId = 1;

    for (int time : times)
    {
        if (held.empty() || (held.size() < 8 && pick (0, 1) == 0))
        {
            held.push_back (nextId);
            events.push_back (on (time, nextId++, (float) pick (30, 90), (float) pick (1, 127) / 127.0f));
        }
        else
        {
            const auto which = held.begin() + pick (0, (int) held.size() - 1);
            events.push_back (off (time, *which));
            held.erase (which);
        }
    }

    for (auto id : held) events.push_back (off (numSamples - 1, id));
    return events;
}

void checkNothingHangs (const Factory& create)
{
    std::mt19937 random (11);
    auto device = prepared (create);
    std::vector<NoteEvent> heard;
    std::size_t played = 0;

    for (int round = 0; round < 100; ++round)
    {
        randomise (*device, random);
        const bool isPlaying = round % 5 != 4;
        const double place = std::uniform_int_distribution (0, 64) (random) * 0.25;
        const auto events = randomNotes (random, 48000, 100);
        const auto out = notesFrom (*device, events, 48000, { .blockSize = std::uniform_int_distribution (1, 700) (random), .startBeat = place, .isPlaying = isPlaying });
        heard.insert (heard.end(), out.begin(), out.end());
        played += pitchesOf (out).size();

        // A seek, sometimes; otherwise only the keys are let go and the notes end by themselves.
        if (round % 3 == 0)
        {
            const auto end = notesFrom (*device, std::vector { NoteEvent { .type = Type::allOff } }, 64, { .startBeat = place + 40 });
            heard.insert (heard.end(), end.begin(), end.end());
            CHECK (soundingAfter (heard).empty());
            CHECK (notesFrom (*device, {}, 48000 * 4, { .startBeat = place + 40 }).empty());
        }
    }

    CHECK (played > 1000);
    if (std::ranges::any_of (device->parameters(), [] (auto& p) { return p.id == "hold"; })) set (*device, "hold", 0);
    const auto rest = notesFrom (*device, {}, 48000 * 60, {});
    heard.insert (heard.end(), rest.begin(), rest.end());
    CHECK (soundingAfter (heard).empty());
}

void checkBlocks (const Factory& create)
{
    std::mt19937 random (5);
    const auto events = randomNotes (random, 96000, 60);

    for (int round = 0; round < 8; ++round)
    {
        INFO ("settings " << round);
        std::vector<NoteEvent> first;

        for (int size : { 512, 1, 17, 64, 333, 4096 })
        {
            INFO ("block size " << size);
            auto device = prepared (create, { 48000, 4096 });
            std::mt19937 same ((unsigned) round);
            if (round > 0) randomise (*device, same);
            const auto out = notesFrom (*device, events, 200000, { .blockSize = size, .startBeat = 3.0 });
            CHECK (std::ranges::is_sorted (out, {}, &NoteEvent::sampleOffset));
            if (first.empty()) { first = out; continue; }

            REQUIRE (out.size() == first.size());
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                CHECK (out[i].type == first[i].type);
                CHECK (out[i].sampleOffset == first[i].sampleOffset);
                CHECK (out[i].pitch == first[i].pitch);
                CHECK (out[i].velocity == first[i].velocity);
            }
        }
    }
}

void checkAllocations (const Factory& create)
{
    std::mt19937 random (3);
    auto device = prepared (create);
    randomise (*device, random);
    auto events = randomNotes (random, 512, 40);
    std::vector<NoteEvent> room (1024);

    CHECK (daw::test::allocationsIn ([&]
    {
        for (int i = 0; i < 200; ++i)
        {
            Block block { .numSamples = 512, .events = std::span (events).first (i % 10 == 0 ? events.size() : 0) };
            block.transport = { 120.0, i * 512 / 24000.0, true };
            NoteOutput output (room);
            device->processNotes (block, output);
        }
        device->reset();
    }) == 0);
}
}

void checkNoteEffect (const Factory& create)
{
    checkNothingHangs (create);
    checkBlocks (create);
    checkAllocations (create);
}
}
