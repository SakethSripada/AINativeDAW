#include "EffectMeasurements.h"
#include "SynthTests.h"
#include "Spectrum.h"
#include "SungMeasurements.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <iostream>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
/** Three "files": a sine at A 440 for two seconds, one that is only heard in its second half, and nothing. */
std::shared_ptr<const SampleBuffer> readTestSound (const std::string& path, std::string& error)
{
    std::vector<float> audio (88200);
    if (path == "sine" || path == "late")
    {
        for (std::size_t i = path == "sine" ? 0 : audio.size() / 2; i < audio.size(); ++i)
            audio[i] = 0.5f * (float) std::sin (twoPi * 440.0 * (double) i / 44100.0);
        return SampleBuffer::create (audio, {}, 44100);
    }

    if (path == "empty") return SampleBuffer::create ({}, {}, 44100);
    error = "there is no such file";
    return nullptr;
}

std::unique_ptr<Processor> withReader()         { return std::make_unique<WavetableDevice> (nullptr, readTestSound); }

/** The synth with nothing but one of the two, playing a file at the root of A 440. */
std::unique_ptr<Processor> player (std::string_view source, std::string_view file, std::vector<Setting> settings, double rate = 48000)
{
    auto device = prepared (withReader, { rate, 512 });
    const std::string prefix (source);
    setText (*device, prefix + ".file", file);
    set (*device, "osc1.on", 0);
    set (*device, prefix + ".on", 1);
    set (*device, prefix + ".root", 69);
    for (auto& s : settings) set (*device, s.id, s.value);
    device->reset();
    return device;
}

/** All the sources that came later, at once. */
const Factory withEverything = [] () -> std::unique_ptr<Processor>
{
    for (int i : { 0, 8, 15 }) (void) FactorySounds::shared().sound (i);
    return withDefaults (WavetableDevice::create, { { "osc3.on", 1 }, { "osc3.unison", 3 }, { "sample.on", 1 }, { "sample.mode", 1 },
                                                    { "grain.on", 1 }, { "grain.density", 40 }, { "grain.pitchSpread", 5 } })();
};
}

TEST_CASE ("the later sources pass the common checks", "[dsp][wavetable][sounds]")
{
    checkCommon (withEverything);
}

TEST_CASE ("no setting of the later sources clicks", "[dsp][wavetable][sounds]")
{
    checkNoClicks (withEverything);
}

TEST_CASE ("the third oscillator is like the others", "[dsp][wavetable][sounds]")
{
    const auto first = synth ({ { "osc1.table", 4 }, { "osc1.position", 40 }, { "osc1.randomPhase", 0 }, { "osc1.unison", 5 } });
    const auto third = synth ({ { "osc1.on", 0 }, { "osc3.on", 1 }, { "osc3.table", 4 }, { "osc3.position", 40 }, { "osc3.randomPhase", 0 }, { "osc3.unison", 5 } });
    const std::array events { on (0, 1, 57) };
    CHECK (differenceDb (play (*first, 24000, events), play (*third, 24000, events)) < -100.0);

    // And it can modulate the first.
    const auto plain = synth ({ playSine }), modulated = synth ({ playSine, { "osc1.modMode", 1 }, { "osc1.modAmount", 50 }, { "osc1.modSource", 3 } });
    CHECK (differenceDb (play (*plain, 9600, events), play (*modulated, 9600, events)) > -20.0);
}

TEST_CASE ("a sample plays in tune at any rate, once or in a loop", "[dsp][wavetable][sounds]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (float note : { 45.0f, 69.0f, 81.5f })
        {
            INFO (note << " at " << rate);
            auto device = player ("sample", "sine", {}, rate);
            const auto audio = play (*device, (std::size_t) (rate * 0.5), std::array { on (0, 1, note) }).left;
            CHECK (pitchOf (audio, (std::size_t) (rate * 0.1), (std::size_t) (rate * 0.2), rate) == Approx (note).margin (0.01));
        }

    const auto levelAfterTheEnd = [] (float mode)
    {
        auto device = player ("sample", "sine", { { "sample.mode", mode } });
        const auto audio = play (*device, 48000 * 5, std::array { on (0, 1, 69) }).left;
        return rms (audio, 48000 * 4, 48000 * 5) / rms (audio, 9600, 48000);
    };
    CHECK (levelAfterTheEnd (0) < 1.0e-4);
    CHECK (levelAfterTheEnd (1) == Approx (1.0).margin (0.05));
    CHECK (levelAfterTheEnd (2) == Approx (1.0).margin (0.05));
}

TEST_CASE ("a sample starts where it is told to, and backward", "[dsp][wavetable][sounds]")
{
    const auto firstLevel = [] (std::vector<Setting> settings)
    {
        auto device = player ("sample", "late", std::move (settings));
        return rms (play (*device, 9600, std::array { on (0, 1, 69) }).left, 2400, 9600);
    };
    CHECK (firstLevel ({}) < 1.0e-5);
    CHECK (firstLevel ({ { "sample.start", 60 } }) > 0.05);
    CHECK (firstLevel ({ { "sample.reverse", 1 } }) > 0.05);
}

TEST_CASE ("a sample played high does not fold back", "[dsp][wavetable][sounds]")
{
    auto device = player ("sample", "sine", { { "sample.mode", 1 }, { "sample.octave", 1 } });
    const auto audio = play (*device, 65536 + 4800, std::array { on (0, 1, 105) }).left;
    const double hz = pitchToHz (117);
    const Spectrum spectrum (audio, 48000, 4800);
    CHECK (spectrum.worstSpurDb (hz, 20, 20000) - spectrum.levelDb (hz) < -60.0);
}

TEST_CASE ("grains keep the pitch while their place stands still or moves", "[dsp][wavetable][sounds]")
{
    for (float scan : { 0.0f, 100.0f, -50.0f })
    {
        INFO ("scan " << scan);
        auto device = player ("grain", "sine", { { "grain.scan", scan }, { "grain.scatter", 20 }, { "grain.size", 200 } });
        const auto audio = play (*device, 48000 * 6, std::array { on (0, 1, 76) }).left;
        const Spectrum spectrum (audio, 48000, 48000 * 3);
        double loudest = -200, at = 0;
        for (double hz = 500; hz < 900; hz += 0.5)
            if (const double level = spectrum.levelDb (hz); level > loudest) { loudest = level; at = hz; }
        CHECK (1200.0 * std::log2 (at / pitchToHz (76)) == Approx (0.0).margin (20.0));
        CHECK (rms (audio, 48000 * 5, 48000 * 6) > 0.02);
    }
}

TEST_CASE ("grains stay about as loud when there are more of them", "[dsp][wavetable][sounds]")
{
    const auto loudness = [] (float density, float size)
    {
        auto device = player ("grain", "sine", { { "grain.density", density }, { "grain.size", size }, { "grain.scatter", 100 } });
        const auto audio = play (*device, 48000 * 4, std::array { on (0, 1, 69) });
        return 20.0 * std::log10 (rms (audio.left, 24000, audio.size()));
    };
    const double usual = loudness (25, 120);
    CHECK (loudness (100, 120) == Approx (usual).margin (3.0));
    CHECK (loudness (200, 1000) == Approx (usual).margin (4.0));
}

TEST_CASE ("sounds that are empty, missing or swapped do no harm", "[dsp][wavetable][sounds]")
{
    for (auto* source : { "sample", "grain" })
    {
        INFO (source);
        auto device = player (source, "sine", { { "sample.mode", 1 } });
        play (*device, 24000, std::array { on (0, 1, 60) });

        const auto file = std::string (source) + ".file";
        const auto& texts = device->data();
        const auto index = (std::size_t) (std::find_if (texts.begin(), texts.end(), [&] (auto& t) { return t.id == file; }) - texts.begin());
        CHECK_FALSE (device->prepareData (index, "missing").error.empty());

        setText (*device, file, "empty");
        const auto silent = play (*device, 48000, {}).left;
        CHECK (rms (silent, 24000, 48000) < 1.0e-5);
        setText (*device, file, "sine");
        CHECK (rms (play (*device, 48000, {}).left, 24000, 48000) > 0.02);
    }
}

TEST_CASE ("every built-in sound is level, clean at its ends and has its pitch", "[dsp][wavetable][sounds]")
{
    for (int i = 0; i < (int) FactorySounds::names.size(); ++i)
    {
        INFO (FactorySounds::names[(std::size_t) i]);
        const auto& s = FactorySounds::shared().sound (i);
        CHECK (s.peak() <= 1.001f);
        CHECK (s.peak() > 0.2f);
        for (int channel : { 0, 1 })
            for (std::int64_t frame : { std::int64_t (0), s.numFrames() - 1 })
                if (i < 16) CHECK (std::abs (s.channel (channel)[frame]) < 0.02f);

        double sum = 0;
        for (std::int64_t frame = 0; frame < s.numFrames(); ++frame) sum += (double) s.channel (0)[frame];
        CHECK (std::abs (sum) / (double) s.numFrames() < 0.002);
    }
}

TEST_CASE ("cost of the recorded sounds", "[.benchmark]")
{
    const auto percent = [] (std::initializer_list<Setting> settings)
    {
        auto device = synth (settings);
        std::vector<NoteEvent> chord;
        for (int i = 0; i < 16; ++i) chord.push_back (on (0, i, 36.0f + 3.0f * (float) i));
        play (*device, 24000, chord);
        double best = 1;
        for (int i = 0; i < 60; ++i)
        {
            const auto start = std::chrono::steady_clock::now();
            play (*device, 2400, {});
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        }
        return best / 0.05 * 100.0;
    };

    std::cout << "16 notes, percent of one core at 48 kHz\n"
              << "  sample in a loop           " << percent ({ { "osc1.on", 0 }, { "sample.on", 1 }, { "sample.sound", 8 }, { "sample.mode", 1 } }) << "\n"
              << "  3 grains at a time         " << percent ({ { "osc1.on", 0 }, { "grain.on", 1 } }) << "\n"
              << "  29 grains at a time        " << percent ({ { "osc1.on", 0 }, { "grain.on", 1 }, { "grain.density", 200 }, { "grain.size", 500 } }) << "\n"
              << "  diode ladder               " << percent ({ { "filter1.on", 1 }, { "filter1.type", 16 }, { "filter1.cutoff", 900 }, { "filter1.resonance", 60 } }) << "\n";

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < (int) FactorySounds::names.size(); ++i) (void) FactorySounds::shared().sound (i);
    std::cout << "  making every built-in sound " << std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() << " s\n";
}

TEST_CASE ("changes while a note sounds leave what plays where it is", "[dsp][wavetable][sounds]")
{
    const auto levelOf = [] (Processor& device, std::size_t length) { return 20 * std::log10 (rms (play (device, length, {}).left, 0, length) + 1.0e-9); };

    // One that has ended doesn't start again.
    auto ended = player ("sample", "sine", {});
    play (*ended, 48000 * 3, std::array { on (0, 1, 69) });
    for (auto [id, value] : { std::pair ("sample.loopStart", 20.0f), std::pair ("sample.route", 2.0f), std::pair ("sample.reverse", 1.0f) })
    {
        INFO (id);
        set (*ended, id, value);
        CHECK (levelOf (*ended, 9600) < -100);
    }

    // Turned on later, it starts where it is told to.
    auto late = player ("sample", "late", { { "sample.on", 0 }, { "sample.start", 60 } });
    play (*late, 9600, std::array { on (0, 1, 69) });
    set (*late, "sample.on", 1);
    CHECK (levelOf (*late, 9600) > -25);

    // Grains don't stop when they are sent elsewhere.
    auto grains = player ("grain", "sine", { { "grain.size", 1000 } });
    play (*grains, 96000, std::array { on (0, 1, 69) });
    const double before = levelOf (*grains, 24000);
    set (*grains, "grain.route", 3);
    CHECK (levelOf (*grains, 4800) > before - 6);
}

TEST_CASE ("a new note in mono starts the sample again, and one in legato doesn't", "[dsp][wavetable][sounds]")
{
    const auto second = [] (float mode)
    {
        auto device = player ("sample", "sine", { { "mode", mode } });
        const auto audio = play (*device, 48000 * 4, std::array { on (0, 1, 69), on (48000 * 3, 2, 69) }).left;
        return rms (audio, 48000 * 3 + 2400, 48000 * 4);
    };
    CHECK (second (1) > 0.05);
    CHECK (second (2) < 1.0e-4);
}

TEST_CASE ("grains stay inside the sound", "[dsp][wavetable][sounds]")
{
    const auto levelAt = [] (std::string_view file, std::vector<Setting> settings, float note = 69)
    {
        auto device = player ("grain", file, std::move (settings));
        return 20 * std::log10 (rms (play (*device, 96000, std::array { on (0, 1, note) }).left, 24000, 96000) + 1.0e-9);
    };

    // The first half of this sound is silent: grains from its start aren't heard, and those from its end are.
    CHECK (levelAt ("late", { { "grain.position", 0 } }) < -100);
    CHECK (levelAt ("late", { { "grain.position", 100 } }) > -25);

    // A long grain of a high note is shortened, or it would run off the end before it is loud.
    CHECK (levelAt ("sine", { { "grain.size", 1000 } }, 105) > levelAt ("sine", { { "grain.size", 1000 } }) - 6);
}

TEST_CASE ("short loops cost no more than long ones", "[dsp][wavetable][sounds]")
{
    for (float mode : { 1.0f, 2.0f })
    {
        auto device = player ("sample", "sine", { { "sample.mode", mode }, { "sample.loopStart", 40 }, { "sample.loopEnd", 40.1f }, { "sample.loopFade", 0 }, { "sample.octave", 4 } });
        std::vector<NoteEvent> chord;
        for (int i = 0; i < 8; ++i) chord.push_back (on (0, i, 60.0f + 5.0f * (float) i));
        CHECK (cpuPercentOf (*device, Stereo (24000), 48000, chord) < 25.0);
    }
}
