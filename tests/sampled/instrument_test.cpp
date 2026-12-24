#include "../Allocations.h"
#include "DeviceTests.h"
#include "TestSounds.h"
#include "sampled/InstrumentDevice.h"
#include "sampled/Packs.h"
#include "dsp/core/Random.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <numbers>

using namespace daw;
using namespace daw::sampled;
using namespace daw::sampled::test;
using namespace daw::dsp::test;
using dsp::NoteEvent;
using enum NoteEvent::Type;

namespace
{
constexpr int latency = Engine::blockSize;

/** The tones, installed as a pack while a test runs. */
struct Tones
{
    Folder folder { "sounds" };
    Tones()                                             { writeTonePack (folder); setPackFolder (folder.path); }
    ~Tones()                                            { setPackFolder ({}); }
};

/** The instrument with a sound already chosen, for checks that know nothing of sounds. */
struct Loaded final : dsp::Processor
{
    std::unique_ptr<dsp::Processor> device = InstrumentDevice::create();

    Loaded()
    {
        const auto data = device->prepareData (InstrumentDevice::soundName, "tones/Tones");
        REQUIRE (data.data != nullptr);
        device->setData (InstrumentDevice::soundName, data.data);
    }

    std::string_view id() const override                { return device->id(); }
    std::string_view name() const override              { return device->name(); }
    bool isInstrument() const override                  { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override { return device->parameters(); }
    void prepare (const dsp::Setup& s) override         { device->prepare (s); }
    void reset() override                               { device->reset(); }
    void setParameter (std::size_t i, float v) override { device->setParameter (i, v); }
    void process (dsp::Block& b) override               { device->process (b); }
    int latencySamples() const override                 { return device->latencySamples(); }
    double tailSeconds() const override                 { return device->tailSeconds(); }
};

std::unique_ptr<dsp::Processor> make()                  { return std::make_unique<Loaded>(); }

std::unique_ptr<dsp::Processor> plain()
{
    auto device = prepared (make);
    set (*device, "humanise", 0);
    device->reset();
    return device;
}

NoteEvent note (NoteEvent::Type type, double seconds, int id, float pitch = 69, float velocity = 0.8f)
{
    return { type, (int) (seconds * 48000), id, pitch, velocity };
}

/** The pitch between two times, from where the tone crosses zero. */
double hzBetween (const std::vector<float>& audio, double from, double to)
{
    double first = -1, last = 0;
    int cycles = -1;

    for (auto i = (std::size_t) (from * 48000); i + 1 < (std::size_t) (to * 48000); ++i)
        if (audio[i] < 0 && audio[i + 1] >= 0)
        {
            last = (double) i + audio[i] / (audio[i] - audio[i + 1]);
            if (first < 0) first = last;
            ++cycles;
        }

    return cycles > 0 ? cycles * 48000.0 / (last - first) : 0;
}

double centsFrom (double hz, double pitch)              { return 1200 * std::log2 (hz / (440 * std::exp2 ((pitch - 69) / 12))); }

double rms (const std::vector<float>& audio, double from, double to)
{
    double sum = 0;
    const auto a = (std::size_t) (from * 48000), b = (std::size_t) (to * 48000);
    for (auto i = a; i < b; ++i) sum += (double) audio[i] * audio[i];
    return std::sqrt (sum / (double) (b - a));
}
}

TEST_CASE ("The instrument passes the checks for every device", "[sampled]")
{
    const Tones tones;
    checkCommon (make);
}

TEST_CASE ("Turning the instrument's knobs doesn't click", "[sampled]")
{
    // These decide how the next note starts, or replace the note that sounds.
    const Tones tones;
    checkNoClicks (make);
}

TEST_CASE ("Notes are in tune, and slides arrive where they should", "[sampled]")
{
    const Tones tones;

    SECTION ("every key")
    {
        for (float pitch : { 45.0f, 57.0f, 60.5f, 63.0f, 64.0f, 72.25f, 81.0f, 90.0f })
        {
            auto device = plain();
            Stereo audio (48000);
            const auto e = note (on, 0, 1, pitch);
            run (*device, audio, 480, { &e, 1 });
            INFO (pitch);
            CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.2, 1), pitch)) < 0.2);
        }
    }

    SECTION ("a slide takes the time it is given, and the bend adds to it")
    {
        auto device = plain();
        Stereo audio (48000 * 3);
        auto slides = note (slide, 0.5, 1, 74);
        slides.slideSeconds = 1;
        auto bends = note (noteBend, 2, 1);
        bends.bendSemitones = -2;
        auto all = note (pitchBend, 2.5, 0);
        all.bendSemitones = 1;
        const NoteEvent events[] { note (on, 0, 1), slides, bends, all };
        run (*device, audio, 512, events);

        CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.2, 0.49), 69)) < 1);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.95, 1.05), 71.5)) < 6);      // on the way
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 1.52, 1.98), 74)) < 1);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 2.05, 2.48), 72)) < 1);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 2.55, 2.98), 73)) < 1);

        // Any jump in the wave is far below what it moves by itself at this pitch.
        float worst = 0;
        for (std::size_t i = 4800; i + 1 < audio.size(); ++i)
            worst = std::max (worst, std::abs (audio.left[i + 1] - 2 * audio.left[i] + audio.left[i - 1]));
        const double level = rms (audio.left, 1.6, 1.9) * std::numbers::sqrt2;
        const double own = level * std::pow (2 * std::numbers::pi * 587.33 / 48000, 2);
        CHECK (worst < own + level * 0.001);
    }
}

TEST_CASE ("Notes on one key end separately", "[sampled]")
{
    const Tones tones;
    auto device = plain();
    Stereo audio (48000 * 2);
    const NoteEvent events[] { note (on, 0, 1), note (on, 0.1, 2), note (off, 0.5, 1), note (off, 1.2, 2) };
    run (*device, audio, 512, events);
    CHECK (rms (audio.left, 0.9, 1.1) > 0.02);
    CHECK (rms (audio.left, 1.8, 2) < 0.0005);
}

TEST_CASE ("Each note has its own place, and hard notes are louder", "[sampled]")
{
    const Tones tones;
    auto device = plain();
    Stereo audio (48000);
    auto left = note (on, 0, 1);
    left.pan = -1;
    run (*device, audio, 512, { &left, 1 });
    CHECK (rms (audio.left, 0.3, 0.9) > 100 * rms (audio.right, 0.3, 0.9));

    const auto levelOf = [] (float velocity, float dynamics)
    {
        auto other = plain();
        set (*other, "dynamics", dynamics);
        Stereo sound (24000);
        const auto e = note (on, 0, 1, 69, velocity);
        run (*other, sound, 512, { &e, 1 });
        return rms (sound.left, 0.2, 0.5);
    };

    CHECK (levelOf (1, 100) > 1.3 * levelOf (0.3f, 100));
    CHECK (levelOf (1, 0) == Catch::Approx (levelOf (0.3f, 0)));
}

TEST_CASE ("Legato slides to the next key and back, and mono strikes it", "[sampled]")
{
    const Tones tones;

    for (float voicing : { 1.0f, 2.0f })
    {
        auto device = plain();
        set (*device, "voiceMode", voicing);
        Stereo audio (48000 * 2);
        const NoteEvent events[] { note (on, 0, 1, 69), note (on, 0.5, 2, 72), note (off, 1, 2), note (off, 1.5, 1) };
        run (*device, audio, 512, events);
        INFO (voicing);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.2, 0.48), 69)) < 1);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.65, 0.98), 72)) < 1);
        CHECK (std::abs (centsFrom (hzBetween (audio.left, 1.15, 1.48), 69)) < 1);
        CHECK (rms (audio.left, 1.9, 2) < 0.001);

        // One note at a time is as loud as one note.
        CHECK (rms (audio.left, 0.7, 0.95) == Catch::Approx (rms (audio.left, 0.2, 0.45)).epsilon (0.05));
    }
}

TEST_CASE ("The sound's own controls can be turned", "[sampled]")
{
    const Tones tones;
    const auto levelWith = [] (float amount)
    {
        auto device = plain();
        set (*device, "c1", amount);
        device->reset();
        Stereo audio (48000);
        const auto e = note (on, 0, 1);
        run (*device, audio, 512, { &e, 1 });
        return levelAt ({ audio.left.begin() + 24000, audio.left.end() }, 880, 48000);
    };

    CHECK (levelWith (0) < -80);
    CHECK (levelWith (100) > -30);
}

TEST_CASE ("Another sound can be chosen while notes ring", "[sampled]")
{
    const Tones tones;
    auto device = InstrumentDevice::create();
    device->prepare ({ 48000, 512, false });
    std::array<float, 512> left, right;
    dsp::Random random (3);
    float last = 0, worst = 0;

    for (int i = 0; i < 400; ++i)
    {
        if (i % 7 == 0)
        {
            const auto data = device->prepareData (InstrumentDevice::soundName, i % 14 == 0 ? "tones/Tones" : "");
            REQUIRE (data.data != nullptr);
            device->setData (InstrumentDevice::soundName, data.data);
        }

        left.fill (0);
        right.fill (0);
        const auto e = note (i % 3 == 0 ? on : off, 0, 1 + i / 3, 48 + 30 * random.unipolar());
        dsp::Block block { left.data(), right.data(), 512 };
        block.events = { &e, 1 };
        const int allocations = daw::test::allocationsIn ([&] { device->process (block); });
        CHECK (allocations == 0);

        for (float x : left)
        {
            REQUIRE (std::isfinite (x));
            worst = std::max (worst, std::abs (x - last));
            last = x;
        }
    }

    CHECK (worst < 0.35f);
}

TEST_CASE ("A damaged sound never comes out, and the next one plays", "[sampled]")
{
    const Tones tones;
    // Samples that aren't numbers, and levels beyond everything the format allows.
    std::vector<float> bad (4800, 0.5f);
    for (std::size_t i = 2000; i < 2010; ++i) bad[i] = std::numeric_limits<float>::quiet_NaN();
    tones.folder.write ("tones/samples/bad.wav", floatWav (bad));
    std::vector<float> huge (4800, 1.0e30f);
    tones.folder.write ("tones/samples/huge.wav", floatWav (huge));
    tones.folder.write ("tones/bad.sfz", "<region> sample=samples/bad.wav");
    tones.folder.write ("tones/huge.sfz", "<region> sample=samples/huge.wav");

    for (const char* opcodes : { "volume=1000", "volume=300", "gain=9999", "volume=nan", "amp_random=9999", "amplitude=1e30", "volume_oncc20=9999 volume_curvecc20=1", "eg01_level1=1 eg01_volume=9999 eg01_sustain=1" })
        tones.folder.write ("tones/" + std::string (opcodes) + ".sfz", "<control> set_cc20=127\n<region> sample=samples/A4.wav " + std::string (opcodes));

    for (const auto& file : std::filesystem::directory_iterator (tones.folder.path / "tones"))
    {
        if (file.path().extension() != ".sfz") continue;
        INFO (file.path().filename().string());
        auto device = prepared (InstrumentDevice::create);
        device->setData (InstrumentDevice::soundName, device->prepareData (InstrumentDevice::soundName, "tones/Tones").data);
        const auto data = device->prepareData (InstrumentDevice::soundFile, file.path().string());
        REQUIRE (data.data != nullptr);
        device->setData (InstrumentDevice::soundFile, data.data);
        Stereo audio (48000);
        const NoteEvent events[] { note (on, 0.1, 1), note (off, 0.5, 1), note (on, 0.6, 2) };
        run (*device, audio, 512, events);
        float peak = 0;
        for (float x : audio.left) { REQUIRE (std::isfinite (x)); peak = std::max (peak, std::abs (x)); }
        CHECK (peak <= 64);

        device->setData (InstrumentDevice::soundFile, device->prepareData (InstrumentDevice::soundFile, "").data);
        Stereo after (48000);
        const auto e = note (on, 0.2, 3);
        run (*device, after, 512, { &e, 1 });
        CHECK (rms (after.left, 0.3, 1) > 0.05);
        CHECK (rms (after.left, 0.3, 1) < 1);
    }
}

TEST_CASE ("A sound that isn't there is named, and the instrument stays silent", "[sampled]")
{
    const Tones tones;
    auto device = InstrumentDevice::create();
    CHECK (device->prepareData (InstrumentDevice::soundName, "tones/Harp").error == "the sound pack Tones has no Harp");
    CHECK (device->prepareData (InstrumentDevice::soundName, "strings/Cello").error.starts_with ("Cello isn't installed. It belongs to the sound pack 'strings'"));
    CHECK (device->prepareData (InstrumentDevice::soundName, "../Cello").data == nullptr);
    CHECK (device->prepareData (InstrumentDevice::soundName, "Tones").data != nullptr);
    CHECK (device->prepareData (InstrumentDevice::soundFile, "/x/y.sf2").error.find ("sound.import") != std::string::npos);

    device->setData (0, device->prepareData (0, "").data);
    device->prepare ({});
    Stereo audio (4800);
    const auto e = note (on, 0, 1);
    run (*device, audio, 512, { &e, 1 });
    CHECK (rms (audio.left, 0, 0.1) == 0);
}

TEST_CASE ("A file takes the place of the sound until it is cleared", "[sampled]")
{
    const Tones tones;
    tones.folder.write ("tones/Low.sfz", "<region> sample=samples/A3.wav pitch_keycenter=69");
    auto created = InstrumentDevice::create();
    auto& device = static_cast<InstrumentDevice&> (*created);
    const auto give = [&] (std::size_t index, const std::string& text) { device.setData (index, device.prepareData (index, text).data); };

    give (0, "tones/Tones");
    give (1, (tones.folder.path / "tones/Low.sfz").string());
    device.prepare ({ 48000, 512, true });
    CHECK (device.sound()->file.filename() == "Low.sfz");
    give (1, "");
    CHECK (device.sound()->file.filename() == "Tones.sfz");
    device.reset();

    Stereo audio (48000);
    const auto e = note (on, 0, 1);
    run (device, audio, 512, { &e, 1 });
    CHECK (std::abs (centsFrom (hzBetween (audio.left, 0.2, 1), 69)) < 3);
}
