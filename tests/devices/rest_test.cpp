#include "devices/Catalog.h"
#include "dsp/core/Random.h"
#include "dsp/core/Rest.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <map>

using namespace daw;
using dsp::NoteEvent;

namespace
{
constexpr double rate = 48000;
constexpr int second = 20 * 48000 + 333;
using Audio = std::pair<std::vector<float>, std::vector<float>>;

using Settings = std::map<std::string_view, float>;

std::unique_ptr<dsp::Processor> prepared (const devices::DeviceType& type, int blockSize, const Settings& settings)
{
    auto device = type.create();
    const auto table = device->parameters();
    for (std::size_t i = 0; i < device->data().size(); ++i) device->setData (i, device->prepareData (i, {}).data);
    for (std::size_t i = 0; i < table.size(); ++i) device->setParameter (i, settings.contains (table[i].id) ? settings.at (table[i].id) : table[i].defaultValue);
    device->prepare ({ rate, blockSize });
    device->reset();
    return device;
}

/** A third of the settings somewhere within their range, always the same for a seed. */
Settings randomSettings (const dsp::Processor& device, std::uint64_t seed)
{
    Settings settings;
    std::uint64_t index = 0;

    for (auto& p : device.parameters())
    {
        const float chance = 0.5f + 0.5f * dsp::Random::hash (seed, index), at = 0.5f + 0.5f * dsp::Random::hash (seed + 100, index);
        ++index;
        if (chance > 0.35f || p.id == "ceiling" || ! p.automatable) continue;
        const float value = p.scale == dsp::Scale::logarithmic ? p.min * std::pow (p.max / p.min, at) : p.min + at * (p.max - p.min);
        settings[p.id] = p.choices.empty() ? value : std::round (value);
    }

    return settings;
}

struct Played { Audio audio; int restingBlocks = 0; };

/** Sound for a moment, a long silence, and sound again from a sample that no block begins at. `later` are
    settings that arrive in the silence. */
Played play (const devices::DeviceType& type, int blockSize, bool mayRest, const Settings& settings = {}, const Settings& later = {})
{
    constexpr int length = second + 96000, burst = 48000;
    auto device = prepared (type, blockSize, settings);
    dsp::Rest rest;
    rest.prepare (rate, 64);
    Played p { { std::vector<float> (length), std::vector<float> (length) } };

    if (! device->isInstrument())
        for (int from : { 0, second })
            for (int i = 0; i < burst; ++i)
            {
                p.audio.first[(std::size_t) (from + i)] = 0.3f * dsp::Random::hash (1, (std::uint64_t) i);
                p.audio.second[(std::size_t) (from + i)] = 0.3f * dsp::Random::hash (2, (std::uint64_t) i);
            }

    for (int start = 0; start < length; start += blockSize)
    {
        std::vector<NoteEvent> events;
        for (int from : { 0, second })
        {
            NoteEvent on;
            on.noteId = from + 1;
            on.pitch = 48;
            if (on.sampleOffset = from - start; device->takesNotes() && on.sampleOffset >= 0 && on.sampleOffset < blockSize) events.push_back (on);
            if (const int off = from + burst - start; device->takesNotes() && off >= 0 && off < blockSize) events.push_back (NoteEvent::end (off, from + 1));
        }

        if (! later.empty() && start / blockSize == 12 * 48000 / blockSize)
        {
            for (std::size_t i = 0; i < device->parameters().size(); ++i)
                if (const auto found = later.find (device->parameters()[i].id); found != later.end()) device->setParameter (i, found->second);
            rest.wake();
        }

        dsp::Transport transport { .beatsPerMinute = 120, .beatPosition = start / 24000.0, .isPlaying = true };
        dsp::Block block { p.audio.first.data() + start, p.audio.second.data() + start, std::min (blockSize, length - start), nullptr, nullptr, events, transport };
        if (mayRest) rest.process (*device, block); else device->process (block);
        p.restingBlocks += rest.isResting() ? 1 : 0;
    }

    return p;
}

double difference (const Audio& a, const Audio& b)
{
    double most = 0;
    for (std::size_t i = 0; i < a.first.size(); ++i) most = std::max ({ most, std::abs ((double) a.first[i] - b.first[i]), std::abs ((double) a.second[i] - b.second[i]) });
    return most;
}
}

TEST_CASE ("devices come back from a rest exactly as if they had never stopped", "[devices][rest]")
{
    int resting = 0;

    for (auto& type : devices::catalog())
    {
        const auto device = type.create();
        if (device->changesNotes() || std::isinf (device->settleSeconds())) continue;
        INFO (type.id);
        const auto rested = play (type, 512, true);
        CHECK (rested.restingBlocks > 0);
        CHECK (difference (rested.audio, play (type, 512, false).audio) < 1.0e-6);
        CHECK (difference (rested.audio, play (type, 97, true).audio) < 1.0e-6);
        ++resting;

        // All kinds of settings, others from the middle of the rest on, and every release at its longest.
        for (std::uint64_t seed = 1; seed <= 4; ++seed)
        {
            INFO ("settings " << seed);
            const auto settings = randomSettings (*device, seed), later = seed % 2 == 0 ? randomSettings (*device, seed + 50) : Settings();
            CHECK (difference (play (type, 512, true, settings, later).audio, play (type, 512, false, settings, later).audio) < 1.0e-6);
        }

        Settings slowest;
        for (auto& p : device->parameters()) if (p.id == "release" || p.id == "hold") slowest[p.id] = p.max;
        if (! slowest.empty()) CHECK (difference (play (type, 512, true, slowest).audio, play (type, 512, false, slowest).audio) < 1.0e-6);
    }

    CHECK (resting >= 15);
}

TEST_CASE ("a held note keeps an instrument awake, and so does a change", "[devices][rest]")
{
    struct Mute final : dsp::Processor
    {
        int blocks = 0;
        std::string_view id() const override                                { return "mute"; }
        std::string_view name() const override                              { return "Mute"; }
        bool isInstrument() const override                                  { return true; }
        std::span<const dsp::ParameterInfo> parameters() const override     { return {}; }
        void prepare (const dsp::Setup&) override                           {}
        void reset() override                                               {}
        void setParameter (std::size_t, float) override                     {}
        void process (dsp::Block&) override                                 { ++blocks; }
        double settleSeconds() const override                              { return 0; }
    } mute;

    dsp::Rest rest;
    rest.prepare (rate, 8);
    std::vector<float> left (480), right (480);
    const auto play = [&] (std::vector<NoteEvent> events, int blocks)
    {
        const int before = mute.blocks;
        for (int i = 0; i < blocks; ++i, events.clear()) rest.process (mute, { left.data(), right.data(), 480, nullptr, nullptr, events, {} });
        return mute.blocks - before;
    };

    CHECK (play ({}, 600) == 500);                      // five seconds
    NoteEvent on;
    on.noteId = 1;
    CHECK (play ({ on }, 600) == 600);
    CHECK (play ({ NoteEvent::end (0, 1) }, 600) <= 502);
    CHECK (rest.isResting());
    rest.wake();
    CHECK (play ({}, 600) == 500);
}
