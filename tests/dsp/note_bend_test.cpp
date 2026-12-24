#include "SampleTests.h"
#include "dsp/devices/bass808/Bass808.h"
#include "dsp/devices/sampler/Sampler.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;
using Type = NoteEvent::Type;

namespace
{
std::unique_ptr<Processor> player()
{
    auto device = prepared ([]
    {
        auto d = SamplerDevice::create();
        static_cast<SamplerDevice&> (*d).setSamples (SampleMap::single (makeSineSample (pitchToHz (60), 48000, 6)));
        return d;
    });
    return device;
}

std::unique_ptr<Processor> synth()
{
    auto device = prepared (WavetableDevice::create);
    set (*device, "osc1.position", 100);       // a sine
    return device;
}

std::unique_ptr<Processor> bass()
{
    auto device = prepared (Bass808Device::create);
    for (auto id : { "punch", "drop", "click", "harmonics", "shape", "drive" }) set (*device, id, device->parameters()[indexOf (*device, id)].min);
    set (*device, "decay", device->parameters()[indexOf (*device, "decay")].max);
    return device;
}

NoteEvent on (int at, int id, float pitch, float bend = 0)      { return { .type = Type::on, .sampleOffset = at, .noteId = id, .pitch = pitch, .bendSemitones = bend }; }
NoteEvent bend (int at, int id, float semitones)                { return { .type = Type::noteBend, .sampleOffset = at, .noteId = id, .bendSemitones = semitones }; }

std::vector<float> play (Processor& device, std::vector<NoteEvent> events, std::size_t length)
{
    Stereo audio (length);
    run (device, audio, 480, events);
    return audio.left;
}

/** Cents away from a pitch, measured where only one note is near. */
double centsOff (std::span<const float> audio, double pitch)    { return centsBetween (measureHz (audio, 48000, pitchToHz (pitch)), pitchToHz (pitch)); }
}

TEST_CASE ("each note of a chord bends on its own", "[dsp][bend]")
{
    for (auto& [name, device] : { std::pair ("sampler", player()), std::pair ("wavetable", synth()) })
    {
        INFO (name);
        const auto audio = play (*device, { on (0, 1, 55, 0.5f), on (0, 2, 67), bend (24000, 1, -3.25f), bend (24000, 2, 4.5f), bend (24000, 9, 12) }, 96000);
        const std::span<const float> before (audio.data() + 4000, 19000), after (audio.data() + 30000, 60000);
        CHECK (std::abs (centsOff (before, 55.5)) < 0.1);
        CHECK (std::abs (centsOff (before, 67)) < 0.1);
        CHECK (std::abs (centsOff (after, 51.75)) < 0.1);
        CHECK (std::abs (centsOff (after, 71.5)) < 0.1);
    }
}

TEST_CASE ("a bent note keeps its bend while another is heard", "[dsp][bend]")
{
    auto device = bass();
    CHECK (std::abs (centsOff (std::span<const float> (play (*device, { on (0, 1, 36, 1.5f) }, 40000)).subspan (10000), 37.5)) < 0.1);

    // The second key takes over the voice and gives it back.
    device = bass();
    set (*device, "glideMode", 1);
    const auto audio = play (*device, { on (0, 1, 36), on (24000, 2, 43, 2), bend (30000, 1, -1), { Type::off, 72000, 2 } }, 144000);
    const std::span<const float> all (audio);
    CHECK (std::abs (centsOff (all.subspan (10000, 14000), 36)) < 0.1);
    CHECK (std::abs (centsOff (all.subspan (40000, 30000), 45)) < 0.1);
    CHECK (std::abs (centsOff (all.subspan (90000, 50000), 35)) < 0.1);
}

TEST_CASE ("bending a note makes no click and doesn't depend on the block size", "[dsp][bend]")
{
    for (auto create : { player, synth, bass })
    {
        const std::vector events { on (0, 1, 48), bend (20000, 1, 12), bend (30000, 1, -12) };
        auto device = create();
        Stereo audio (40000), again (40000);
        run (*device, audio, 480, events);
        auto other = create();
        run (*other, again, 37, events);
        CHECK (differenceDb (audio, again) < -100);

        // An octave up is a wave four times as sharp, and no more.
        const std::span<const float> left (audio.left);
        CHECK (roughness (left.subspan (19500, 20500)) < 4.6f * roughness (left.subspan (10000, 9000)));
    }
}

TEST_CASE ("pressure, timbre and the wheel move what the synth connects them to", "[dsp][bend]")
{
    const auto levelWith = [] (int source, NoteEvent event)
    {
        auto device = synth();
        set (*device, "osc1.level", -12);
        set (*device, "mod1.source", (float) source);

        const auto& destinations = device->parameters()[indexOf (*device, "mod1.target")].choices;
        const auto level = std::find (destinations.begin(), destinations.end(), "Osc 1 level");
        REQUIRE (level != destinations.end());
        set (*device, "mod1.target", (float) (level - destinations.begin()));
        set (*device, "mod1.amount", 100);

        auto audio = play (*device, { on (0, 1, 60), event }, 48000);
        audio.erase (audio.begin(), audio.begin() + 24000);
        return levelAt (audio, pitchToHz (60), 48000);
    };

    auto probe = synth();
    const auto sources = probe->parameters()[indexOf (*probe, "mod1.source")].choices;
    const auto number = [&] (std::string_view name) { return (int) (std::find (sources.begin(), sources.end(), name) - sources.begin()); };
    const NoteEvent nothing { .type = Type::pitchBend };
    const double quiet = levelWith (0, nothing);

    for (auto [name, type] : { std::pair ("Pressure", Type::pressure), std::pair ("Pressure", Type::channelPressure),
                               std::pair ("Timbre", Type::timbre), std::pair ("Mod wheel", Type::wheel) })
    {
        INFO (name);
        REQUIRE (number (name) < (int) sources.size());
        CHECK (levelWith (number (name), nothing) == Approx (quiet).margin (0.01));
        CHECK (levelWith (number (name), { .type = type, .sampleOffset = 9000, .noteId = 1, .value = 0.5f }) > quiet + 3);
    }

    CHECK (levelWith (number ("Pressure"), { .type = Type::pressure, .sampleOffset = 9000, .noteId = 2, .value = 0.5f }) == Approx (quiet).margin (0.01));
}
