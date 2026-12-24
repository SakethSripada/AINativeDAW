#include "ModulationFixture.h"
#include "Allocations.h"
#include "commands/DeviceCommands.h"
#include "commands/ModulationCommands.h"
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <numbers>

using namespace daw;
using Catch::Approx;
using Fixture = test::ModulationFixture;

namespace
{
constexpr float minus90dB = 3.16e-5f;

/** Every kind of source, each moving a probe by half of its range. */
struct SourceCase { const char* name; const char* script; };

constexpr SourceCase sources[]
{
    { "lfo", "m = mod.add(p, lfo); m.length = 1/8; m.smooth = 20ms; m.swing = 20" },
    { "free random lfo", "m = mod.add(p, lfo); m.sync = off; m.rate = 7.3Hz; m.shape = 'Smooth Random'" },
    { "lfo from notes", "m = mod.add(p, lfo); m.start = Note; m.length = 1/2; m.delay = 0.05s; m.rise = 0.1s; m.shape = Custom; m.curve = '0=0 0.25=1~.5 0.5=0.3_ 0.75=0'; m.source = n" },
    { "steps", "m = mod.add(p, steps); m.values = '100 0 50 -20'; m.glide = 50%" },
    { "envelope", "m = mod.add(p, envelope); m.source = n; m.attack = 30ms; m.sustain = 30%" },
    { "random", "m = mod.add(p, random); m.smooth = 40%; m.chance = 60%" },
    { "notes", "m = mod.add(p, notes); m.source = n; m.low = 48; m.high = 72; m.glide = 50ms" },
    { "macro", "m = mod.add(p, macro); m.value = 20%; automation.set(m.value, '1=0% 2=100%~.3 3=30%')" },
    { "lfo moved by an lfo", "l = mod.add(p, lfo); l.length = 1/2; m = mod.add(p, macro); m.value = 50%; mod.route(l, m.value, 50%)" },
    { "follower", "m = mod.add(p, follower); m.source = s; m.attack = 3ms; m.lowCut = 100Hz" },
    { "follower of hits", "m = mod.add(p, follower); m.source = s; m.mode = Hits; m.hold = 20ms" }
};

struct SourceFixture : Fixture
{
    /** The sound that is followed is only on the right, and play() looks at the left. */
    void add (const SourceCase& source)
    {
        run ("s = track.add('Sound'); s.pan = 100; device.add(s, 'pulses'); n = track.add('Notes'); clip.add(n, at=1, len=2bar, notes='C4@1:.5 E4@2.5 G3@4:.5 | C5@1.25 C4@3:1')\n"
             "p = track.add('Probe'); d = device.add(p, 'valueprobe'); " + std::string (source.script) + "; mod.route(m, d.value, 40%)");
    }
};
}

TEST_CASE_METHOD (Fixture, "a modulated value follows its formula in an export", "[modulation]")
{
    const double hertz = GENERATE (1.0, 4.0, 16.0);
    const bool hasLatency = GENERATE (false, true);
    run ("t = track.add('Probe'); d = device.add(t, 'valueprobe'); m = mod.add(t, lfo); m.sync = off; m.smooth = 0ms; m.rate = " + std::to_string (hertz) + "Hz; mod.route(m, d.value, 40%)");

    // A device with latency in front makes the engine move the reading position.
    if (hasLatency) run ("l = device.add(t1, 'limiter'); device.move(l); l.lookahead = 5ms");

    const auto audio = play (3.0);
    float largest = 0;
    int read = 0;

    // Values are worked out at every 64th sample.
    for (std::size_t i = 0; i < audio.size(); i += 64)
    {
        const double expected = 0.5 + 0.4 * std::sin (2.0 * std::numbers::pi * hertz * (double) i / sampleRate);
        largest = std::max (largest, std::abs (audio[i] - (float) expected));
        ++read;
    }

    CHECK (read > 2000);
    CHECK (largest < 0.01f * 0.4f);
}

TEST_CASE_METHOD (SourceFixture, "modulation doesn't depend on the block size or on where playback starts", "[modulation]")
{
    const auto source = GENERATE (from_range (std::begin (sources), std::end (sources)));
    INFO (source.name);
    add (source);
    const auto whole = play (4.0);
    CHECK (*std::ranges::max_element (whole) - *std::ranges::min_element (whole) > 0.1f);

    for (int blockSize : { 32, 64, 441, 2048 })
    {
        INFO ("blocks of " << blockSize);
        CHECK (largestDifference (whole, play (4.0, blockSize)) < minus90dB);
    }

    // A follower has to hear something first, as any device does.
    if (! std::string_view (source.name).starts_with ("follower"))
        CHECK (largestDifference (whole, play (2.0, 512, 2.0), (std::size_t) (2.0 * sampleRate)) < minus90dB);
}

TEST_CASE_METHOD (SourceFixture, "a follower across tracks is the same with any number of threads", "[modulation]")
{
    add (sources[9]);
    setAudioThreads (*engine, 1);
    const auto expected = play (1.0, 128);
    CHECK (*std::ranges::max_element (expected) > 0.6f);

    for (int n = 0; n < 20; ++n)
    {
        setAudioThreads (*engine, n % 2 == 0 ? 8 : 1);
        CHECK (largestDifference (play (1.0, 128), expected) == 0.0f);
    }
}

TEST_CASE_METHOD (SourceFixture, "a follower stays in time when the track it follows has latency", "[modulation]")
{
    add (sources[9]);
    const auto expected = play (2.0);
    run ("l = device.add(t1, 'limiter'); l.lookahead = 5ms");
    CHECK (largestDifference (play (2.0), expected) < 0.005f);
}

TEST_CASE_METHOD (Fixture, "a follower on a track hears what arrives at the device", "[modulation]")
{
    run ("t = track.add('Sound'); device.add(t, 'valueprobe'); u = device.add(t, 'utility'); f = mod.add(t, follower); f.attack = 1ms; mod.route(f, u.gain, -10%)");
    const auto audio = play (1.0);
    const auto quieter = audio[40000];
    run ("mod.clear(m1)");
    CHECK (quieter < play (1.0)[40000] * 0.9f);
}

TEST_CASE_METHOD (SourceFixture, "playing leaves modulators and what they move as saved", "[modulation]")
{
    const auto source = GENERATE (from_range (std::begin (sources), std::end (sources)));
    INFO (source.name);
    add (source);
    runMessages (30);
    const auto before = flushed();
    play (1.0);
    runMessages (30);
    CHECK (firstDifference (before, flushed()) == "");
}

TEST_CASE_METHOD (Fixture, "changes to a modulator are heard after an undo as well", "[modulation]")
{
    run ("t = track.add('Probe'); d = device.add(t, 'valueprobe'); m = mod.add(t, macro); mod.route(m, d.value, 40%)");
    CHECK (play (0.1)[1000] == Approx (0.5f));
    run ("m1.value = 100%");
    CHECK (play (0.1)[1000] == Approx (0.9f));
    REQUIRE (session.undo());
    CHECK (play (0.1)[1000] == Approx (0.5f));
    run ("m1.value = 100%; mod.delete(m1)");
    CHECK (play (0.1)[1000] == Approx (0.5f));
    REQUIRE (session.undo());
    REQUIRE (session.redo());
    REQUIRE (session.undo());
    run ("m1.value = 50%");
    CHECK (play (0.1)[1000] == Approx (0.7f));
}

TEST_CASE_METHOD (Fixture, "an envelope starts with the note when swing or the tempo changes", "[modulation][swing]")
{
    run ("song.tempo = 120; n = track.add('Notes'); clip.add(n, at=1, notes='C4@1.25:1')\n"
         "p = track.add('Probe'); d = device.add(p, 'valueprobe'); m = mod.add(p, envelope); m.source = n; m.attack = 0.1ms; m.sustain = 100%; mod.route(m, d.value, 40%)");
    const auto start = [&]
    {
        const auto audio = play (1.0);
        return (double) (std::find_if (audio.begin(), audio.end(), [] (float v) { return v > 0.8f; }) - audio.begin()) / sampleRate;
    };
    CHECK (start() == Approx (0.125).margin (0.004));
    run ("song.swing = 100");
    CHECK (start() == Approx (0.1875).margin (0.004));
    run ("pat1.groove = '0 -20'");
    CHECK (start() == Approx (0.1).margin (0.004));
    run ("tempo.set(at=1.2, bpm=60); clip.move(c1, to=1.2)");
    CHECK (start() == Approx (0.7).margin (0.004));
}

TEST_CASE_METHOD (Fixture, "modulators keep moving while the song stands still", "[modulation]")
{
    run ("t = track.add('Probe'); d = device.add(t, 'valueprobe'); m = mod.add(t, lfo); m.sync = off; m.rate = 20Hz; mod.route(m, d.value, 40%)");
    auto& device = *session.project().device (1);
    auto& value = *device.getAutomatableParameterByID ("value");
    auto& modulator = *dynamic_cast<modulation::Modulator*> (session.project().modulator (1));
    modulator.update();

    std::set<float> moving, still;
    device.isSongMoving = false;
    for (int i = 0; i < 5; ++i) { moving.insert (*modulator.getValueAtEditTime ({}, value)); juce::Thread::sleep (3); }
    device.isSongMoving = true;
    for (int i = 0; i < 5; ++i) { still.insert (*modulator.getValueAtEditTime ({}, value)); juce::Thread::sleep (3); }
    CHECK (moving.size() == 5);
    CHECK (still.size() == 1);
}

TEST_CASE_METHOD (SourceFixture, "modulators need no memory while they play", "[modulation]")
{
    const auto& source = sources[GENERATE (range (0, (int) std::size (sources)))];
    INFO (source.name);
    add (source);
    play (0.1);                                         // makes everything ready
    auto& device = *session.project().device (2);
    auto& value = *device.getAutomatableParameterByID ("value");
    std::set<float> values;

    for (int i = 0; i < 200; ++i)
    {
        CHECK (test::allocationsIn ([&] { device.updateParameterStreams (te::TimePosition::fromSeconds (i * 0.01)); }) == 0);
        values.insert (value.getCurrentValue());
    }

    CHECK ((values.size() > 1 || source.name == std::string_view ("follower") || source.name == std::string_view ("follower of hits")));

    modulation::FollowerTap tap;
    tap.prepare (sampleRate);
    std::array<float, 512> sound;
    sound.fill (0.5f);
    CHECK (test::allocationsIn ([&] { tap.process (sound.data(), sound.data(), 512, 0, true, [] (auto) { return modulation::FollowerSettings { .lowCut = 100 }; }); }) == 0);
}

TEST_CASE_METHOD (Fixture, "a held note keeps its envelope up under shorter ones", "[modulation]")
{
    run ("n = track.add('Notes'); clip.add(n, at=1, len=2bar, notes='C2@1:8 E3@2:.2 G3@3:.2')\n"
         "p = track.add('Probe'); d = device.add(p, 'valueprobe'); m = mod.add(p, envelope); m.source = n; m.sustain = 60%; m.decay = 50ms; m.release = 100ms; mod.route(m, d.value, 50%)");
    const auto audio = play (5.0);
    for (double seconds : { 0.45, 0.95, 1.5, 3.9 }) CHECK (audio[(std::size_t) (seconds * sampleRate)] == Approx (0.8f).margin (0.001));
    CHECK (audio[(std::size_t) (4.2 * sampleRate)] == Approx (0.5f).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "a modulator that moves another one does so in a project that was just opened", "[modulation]")
{
    // The one that is moved stands first, so the others aren't there yet when it is loaded.
    run ("p = track.add('Probe'); d = device.add(p, 'valueprobe'); a = mod.add(p, macro); b = mod.add(p, macro); c = mod.add(p, macro)\n"
         "mod.route(a, d.value, 40%); mod.route(b, a.value, 100%); mod.route(c, b.value, 50%); c.value = 100%");
    CHECK (play (0.1)[2000] == Approx (0.7f));
    const auto reopened = openProject (*engine, flushed());
    REQUIRE (reopened != nullptr);
    CHECK (renderAudio (*reopened, { .to = 0.1, .bitDepth = 32 }).getSample (0, 2000) == Approx (0.7f));
}

TEST_CASE_METHOD (Fixture, "modulators that share what moves them don't take longer and longer", "[modulation]")
{
    // Every one is moved by both of the layer before, so there are a billion ways through.
    constexpr int numLayers = 30;
    std::string script = "p = track.add('Probe'); d = device.add(p, 'valueprobe')\n";

    for (int i = 0; i < numLayers; ++i)
        for (const std::string side : { "a", "b" })
        {
            const auto name = side + std::to_string (i), before = std::to_string (i - 1);
            script += name + " = mod.add(p, macro)\n";
            if (i > 0) script += "mod.route(a" + before + ", " + name + ".value, 50%); mod.route(b" + before + ", " + name + ".value, 50%)\n";
        }

    run (script + "mod.route(a29, d.value, 40%); a0.value = 50%; b0.value = 100%");
    CHECK (play (0.5)[20000] == Approx (0.5f + 0.4f * 0.75f));
    CHECK (contains (errorFrom ("mod.route(m59, m1.value, 10%)"), "loop"));
}

TEST_CASE_METHOD (Fixture, "a project with impossible settings opens and plays", "[modulation]")
{
    const std::string type = GENERATE ("lfo", "steps", "random", "envelope", "notes");
    const float wrong = GENERATE (40.0f, -3.0f, 1.0e9f, std::numeric_limits<float>::quiet_NaN());
    INFO (type << " with " << wrong);
    run ("t = track.add('Probe'); d = device.add(t, 'valueprobe'); f = device.add(t, 'filter'); m = mod.add(t, " + type + "); mod.route(m, d.value, 40%); k = mod.add(t, macro); k.value = 100%");

    // Commands refuse to move these.
    for (auto* parameter : dynamic_cast<modulation::Modulator&> (*session.project().modulator (1)).parameters())
        if (! parameter->info.automatable)
            commands::connect (*parameter, dynamic_cast<modulation::Modulator&> (*session.project().modulator (2)), 0.0f, 1.0f, 0.0f);

    auto state = flushed();
    const std::function<void (juce::ValueTree)> spoil = [&] (juce::ValueTree tree)
    {
        std::span<const dsp::ParameterInfo> parameters;
        if (const auto* found = modulation::findType (tree[ids::modulatorType].toString().toStdString())) parameters = found->parameters;
        const auto device = tree[ids::deviceType].toString() == "filter" ? devices::findType ("filter")->create() : nullptr;
        if (device != nullptr) parameters = device->parameters();
        for (auto& p : parameters) tree.getOrCreateChildWithName ("DAW_VALUES", nullptr).setProperty (juce::Identifier (juce::String (p.id.data(), p.id.size())), wrong, nullptr);
        if (parameters.empty()) for (auto child : tree) spoil (child);
    };
    spoil (state);

    const auto project = openProject (*engine, state);
    REQUIRE (project != nullptr);
    CHECK_THAT (commands::describeModulator (*project, { Kind::modulator, 1 }), Catch::Matchers::ContainsSubstring ("d1.value +40%"));
    CHECK_THAT (commands::describeDevice (*project, { Kind::device, 2 }), Catch::Matchers::ContainsSubstring ("filter"));
    const auto audio = renderAudio (*project, { .to = 0.5, .bitDepth = 32 });
    CHECK (std::isfinite (audio.getRMSLevel (0, 0, audio.getNumSamples())));
}

TEST_CASE_METHOD (Fixture, "the time that many modulators take", "[.modulation-load]")
{
    constexpr int numTracks = 100, numRoutes = 5;
    const std::string type = GENERATE ("lfo", "envelope", "random");
    std::string script = "n = track.add('Notes'); clip.add(n, at=1, len=2bar, notes='C4@1:.5 E4@2.5 G3@4:.5')\n";
    for (int i = 0; i < numTracks; ++i)
        script += "t = track.add('T" + std::to_string (i) + "'); f = device.add(t, 'filter')\n";
    run (script + "p = track.add('Probe'); device.add(p, 'pulses')");

    const auto secondsFor = [this]
    {
        setAudioThreads (*engine, 1);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        play (10.0);
        return (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
    };

    play (0.1);
    const double without = secondsFor();
    script.clear();
    const char* const targets[] { "cutoff", "resonance", "drive", "output", "mix" };

    for (int i = 0; i < numTracks; ++i)
        for (int n = 0; n < numRoutes; ++n)
            script += "m = mod.add(t" + std::to_string (i + 2) + ", " + type + "); mod.route(m, d" + std::to_string (i + 1) + "." + targets[n] + ", 10%)\n";

    run (script);
    const double with = secondsFor();

    auto& modulator = *dynamic_cast<modulation::Modulator*> (session.project().modulator (1));
    auto& target = *session.project().device (1)->getAutomatableParameterByID ("cutoff");
    constexpr int numValues = 1000000;
    const auto start = juce::Time::getMillisecondCounterHiRes();
    float sum = 0;
    for (int i = 0; i < numValues; ++i) sum += *modulator.getValueAtEditTime (te::TimePosition::fromSamples (i * 64, sampleRate), target);
    const double nanoseconds = (juce::Time::getMillisecondCounterHiRes() - start) * 1.0e6 / numValues;

    WARN (type << ": " << nanoseconds << " ns for one value, so " << nanoseconds * 1.0e-9 * numTracks * numRoutes * sampleRate / 64.0 * 100.0
          << "% of a core for 500 routes; ten seconds of 100 filters took " << without << " s without and " << with << " s with them (" << sum << ")");
}
