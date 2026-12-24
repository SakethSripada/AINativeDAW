#include "FmTests.h"
#include "dsp/devices/fm/FmAlgorithms.h"
#include "dsp/devices/fm/FmGraph.h"
#include "dsp/devices/fm/FmWaves.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

TEST_CASE ("the FM synth passes the common checks", "[dsp][fm]")        { checkCommon (makeFm); }

TEST_CASE ("no FM setting clicks when stepped", "[dsp][fm]")
{
    // The second operator turns the first, so that its settings are heard as well.
    constexpr Setting heard[] { { "op2.on", 1 }, { "op1.from2", 40 }, { "op2.ratio", 2 } };

    // Pitches jump on purpose.
    constexpr std::string_view jumps[] { "op1.ratio", "op1.hertz", "op1.detune", "op1.offset", "op2.ratio", "op2.offset", "op2.hertz", "op1.tuning", "op2.tuning",
                                         "unisonDetune",

                                         // These start a note in the middle, or turn a pure tone into a rich one within milliseconds.
                                         "env1.delay", "op1.delay", "op2.delay", "op1.feedback", "op2.feedback", "op2.from1", "op2.velocity" };
    checkNoClicks (makeFm, jumps, heard);
}

TEST_CASE ("sidebands of phase modulation are as strong as Bessel functions say", "[dsp][fm]")
{
    // A modulator a little above seven times the note keeps every sideband apart.
    constexpr double ratio = 7.13;
    const double hz = pitchToHz (45);

    for (double index : { 0.5, 1.5, 3.0, 6.0 })
        for (double rate : { 44100.0, 96000.0 })
        {
            INFO ("index " << index << " at " << rate);
            const auto spectrum = fmSpectrum ({ { "op2.on", 1 }, { "op2.ratio", (float) ratio }, { "op1.from2", amountFor (index) }, { "velocity", 0 } }, 45, rate);

            for (int n = -5; n <= 5; ++n)
                if (const double expected = 0.5 * std::abs (besselJ (std::abs (n), index)); expected > 1.0e-3)
                    CHECK (std::abs (spectrum.levelDb (std::abs (hz * (1 + n * (double) (float) ratio))) - 20 * std::log10 (expected)) < 0.1);
        }
}

TEST_CASE ("feedback adds the overtones that theory gives", "[dsp][fm]")
{
    const double hz = pitchToHz (45), depth = 0.8;
    const auto spectrum = fmSpectrum ({ { "op1.feedback", feedbackFor (depth) }, { "velocity", 0 } }, 45);

    for (int h = 1; h <= 10; ++h)
        CHECK (std::abs (spectrum.levelDb (h * hz) - 20 * std::log10 (0.5 * 2 / (h * depth) * std::abs (besselJ (h, h * depth)))) < 1);
}

TEST_CASE ("strong FM stays in tune and clean over the keyboard", "[dsp][fm]")
{
    const auto spurs = [] (std::initializer_list<Setting> settings, float note, double rate)
    {
        const auto spectrum = fmSpectrum (settings, note, rate);
        const double hz = pitchToHz ((double) note);
        double loudest = -200;
        for (int h = 1; h * hz < 20000; ++h) loudest = std::max (loudest, spectrum.levelDb (h * hz));
        return spectrum.worstSpurDb (hz, 20, 20000) - loudest;
    };

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float note : { 36.0f, 60.0f, 84.0f, 96.0f, 108.0f })
        {
            INFO ("note " << note << " at " << rate);
            CHECK (spurs ({ { "op1.feedback", feedbackFor (0.9) } }, note, rate) < -70);
            CHECK (spurs ({ { "op2.on", 1 }, { "op1.from2", 80 }, { "op2.ratio", 3 } }, note, rate) < -75);
            CHECK (spurs ({ { "op2.on", 1 }, { "op3.on", 1 }, { "op1.from2", 60 }, { "op2.from3", 60 }, { "op3.ratio", 2 }, { "op2.ratio", 5 } }, note, rate) < -65);
            CHECK (spurs ({ { "op1.wave", 9 }, { "op2.on", 1 }, { "op1.from2", 30 } }, note, rate) < -65);
            CHECK (spurs ({ { "op2.wave", 9 }, { "op2.on", 1 }, { "op1.from2", 60 } }, note, rate) < -65);
            CHECK (spurs ({ { "op1.wave", 9 }, { "op2.wave", 9 }, { "op2.on", 1 }, { "op1.from2", 25 } }, note, rate) < -65);
            CHECK (spurs ({ { "op1.wave", 9 }, { "op1.feedback", 25 } }, note, rate) < -65);
            CHECK (spurs ({ { "op1.keyAbove", 6 }, { "op1.feedback", 40 } }, note, rate) < -70);
        }
}

TEST_CASE ("every waveform is clean and none is much louder than a sine", "[dsp][fm]")
{
    for (int wave = 0; wave < fm::wave::noise; ++wave)
    {
        INFO (fm::waveNames[(std::size_t) wave]);
        auto device = fmSynth ({ { "op1.wave", (float) wave }, { "velocity", 0 } });
        const auto audio = play (*device, 4096 + 65536, std::array { on (0, 1, 84) }).left;
        const Spectrum spectrum (audio, 48000, 4096);
        CHECK (spectrum.worstSpurDb (pitchToHz (84), 20, 20000) < -90);
        const double level = 20 * std::log10 (rms (audio, 4096, audio.size()) / (0.5 * std::sqrt (0.5)));
        CHECK (level > -10);
        CHECK (level < 3);
    }
}

TEST_CASE ("operators are worked out in the order they need each other", "[dsp][fm]")
{
    const auto bit = [] (int n) { return (std::uint8_t) (1u << (n - 1)); };
    fm::Graph::Inputs inputs {};

    // 1 <- 3 <- 2, 5 and 6 around in a circle into 1, 4 with feedback into nothing.
    inputs[0] = (std::uint8_t) (bit (3) | bit (6));
    inputs[2] = bit (2);
    inputs[4] = bit (6);
    inputs[5] = bit (5);
    inputs[3] = bit (4);
    const auto graph = fm::Graph::of (inputs, bit (1));

    CHECK (graph.needed == (bit (1) | bit (2) | bit (3) | bit (5) | bit (6)));
    REQUIRE (graph.numSteps == 4);
    CHECK (graph.steps[3].members[0] == 0);
    int seen = 0, loops = 0;
    for (int i = 0; i < graph.numSteps; ++i)
    {
        const auto& step = graph.steps[(std::size_t) i];
        if (step.members[0] == 1) CHECK (seen == 0);
        if (step.members[0] == 2) CHECK (seen == 1);
        seen += step.members[0] == 1 || step.members[0] == 2;
        if (step.isLoop) { ++loops; CHECK (step.numMembers == 2); CHECK (step.members[0] == 5); }
    }
    CHECK (loops == 1);
}

TEST_CASE ("a circle through two operators sounds the same whichever way it is worked out", "[dsp][fm]")
{
    // Closing the circle with next to nothing must not change what is there already.
    const auto render = [] (float closing)
    {
        auto device = fmSynth ({ { "op2.on", 1 }, { "op2.from1", 50 }, { "op2.output", 100 }, { "op1.from2", closing }, { "op1.output", 0 } });
        return play (*device, 24000, std::array { on (0, 1, 60) });
    };
    CHECK (differenceDb (render (0), render (0.01f)) < -90);
}

TEST_CASE ("ratio, fixed pitch, detune and offset set the frequency", "[dsp][fm]")
{
    const auto pitch = [] (std::initializer_list<Setting> settings, float note)
    {
        auto device = fmSynth (settings);
        return pitchOf (play (*device, 48000, std::array { on (0, 1, note) }).left, 24000, 20000);
    };

    CHECK (std::abs (pitch ({ { "op1.ratio", 3 } }, 60) - (60 + 12 * std::log2 (3.0))) < 0.001);
    CHECK (std::abs (pitch ({ { "op1.tuning", 1 }, { "op1.hertz", 440 } }, 40) - 69) < 0.001);
    CHECK (std::abs (pitch ({ { "op1.detune", 25 } }, 60) - 60.25) < 0.001);
    CHECK (std::abs (pitch ({ { "op1.offset", 10 } }, 69) - (69 + 12 * std::log2 (450.0 / 440.0))) < 0.001);
}

TEST_CASE ("envelopes, velocity and key scaling shape each operator", "[dsp][fm]")
{
    const auto levelDb = [] (std::initializer_list<Setting> settings, NoteEvent note, double seconds)
    {
        auto device = fmSynth (settings);
        const auto audio = play (*device, 96000, std::array { note });
        const auto at = (std::size_t) (seconds * 48000);
        return 20 * std::log10 (rms (audio.left, at, at + 960) / (0.5 * std::sqrt (0.5)));
    };

    const std::initializer_list<Setting> stages { { "velocity", 0 }, { "op1.decay", 0.2f }, { "op1.break", -20 }, { "op1.slope", 5 }, { "op1.sustain", -6 }, { "op1.decayCurve", -100 } };
    CHECK (std::abs (levelDb (stages, on (0, 1, 69), 0.2) + 20) < 1);
    CHECK (std::abs (levelDb (stages, on (0, 1, 69), 1.7) - 20 * std::log10 (0.1 + 0.3 * (dbToGain (-6) - 0.1))) < 0.2);

    CHECK (std::abs (levelDb ({ { "velocity", 0 }, { "op1.velocity", 24 } }, on (0, 1, 69, 0.5f), 1) + 12) < 0.1);
    CHECK (std::abs (levelDb ({ { "velocity", 0 }, { "op1.velocity", -24 } }, on (0, 1, 69, 0.5f), 1) + 12) < 0.1);
    CHECK (std::abs (levelDb ({ { "velocity", 0 }, { "op1.keyAbove", -6 } }, on (0, 1, 84), 1) + 12) < 0.1);
    CHECK (std::abs (levelDb ({ { "velocity", 0 }, { "op1.keyBelow", -3 } }, on (0, 1, 36), 1) + 6) < 0.5);

    // Two octaves up, everything takes a quarter of the time.
    const std::initializer_list<Setting> scaled { { "velocity", 0 }, { "op1.keyTimes", 100 }, { "op1.decay", 0.8f }, { "op1.break", -40 }, { "op1.sustain", -40 } };
    CHECK (std::abs (levelDb (scaled, on (0, 1, 84), 0.22) + 40) < 1);
    CHECK (levelDb (scaled, on (0, 1, 60), 0.22) > -30);
}

TEST_CASE ("a looped envelope goes on until the note is let go", "[dsp][fm]")
{
    auto device = fmSynth ({ { "op1.decay", 0.05f }, { "op1.break", -60 }, { "op1.slope", 0.05f }, { "op1.sustain", -60 }, { "op1.loop", 1 }, { "op1.release", 0.02f } });
    const auto audio = play (*device, 96000, std::array { on (0, 1, 60), off (48000, 1) });
    int rises = 0;
    bool wasLoud = false;

    for (std::size_t i = 0; i + 480 < 48000; i += 480)
    {
        const bool isLoud = rms (audio.left, i, i + 480) > 0.1;
        rises += isLoud && ! wasLoud;
        wasLoud = isLoud;
    }

    CHECK (rises >= 8);
    CHECK (rms (audio.left, 60000, 96000) < 1.0e-4);
}

TEST_CASE ("a note ends with its operators, and the tail says when", "[dsp][fm]")
{
    auto device = fmSynth ({ { "op1.release", 0.5f } });
    CHECK (device->tailSeconds() > 0.5);
    CHECK (device->tailSeconds() < 1);

    const auto audio = play (*device, 96000, std::array { on (0, 1, 60), off (4800, 1) });
    CHECK (rms (audio.left, 4800 + 12000, 4800 + 14400) > 1.0e-4);
    CHECK (rms (audio.left, 4800 + 26000, 96000) < 1.0e-5);
    CHECK (device->meterValue (0) == 0.0f);

    // A plucked sound lets go of its voice too, once it is over.
    auto pluck = fmSynth ({ { "op1.decay", 0.1f }, { "op1.break", -60 }, { "op1.sustain", -60 }, { "op1.slope", 0.01f } });
    (void) play (*pluck, 48000, std::array { on (0, 1, 60), off (24000, 1) });
    CHECK (pluck->meterValue (0) == 0.0f);
}

TEST_CASE ("a voice that ends by itself lets its filter ring out", "[dsp][fm]")
{
    // Feedback leaves DC, which the voice takes away until its very end.
    auto device = fmSynth ({ { "op1.feedback", 40 }, { "op1.release", 0.05f }, { "op2.on", 1 }, { "op1.from2", 40 }, { "op2.phase", 90 },
                             { "filter1.on", 1 }, { "filter1.cutoff", 300 }, { "filter1.resonance", 60 } });
    const auto audio = play (*device, 96000, std::array { on (0, 1, 36), off (24000, 1) });
    for (std::size_t at = 25000; at < 90000; at += 400)
        CHECK (largestBend (audio.left, at, at + 400) < 1.5f * largestBend (audio.left, at - 400, at) + 2.0e-5f);
    CHECK (device->meterValue (0) == 0.0f);
}

TEST_CASE ("copies of a unison are wide, detuned and no louder", "[dsp][fm]")
{
    const auto play8 = [] (float copies)
    {
        auto device = fmSynth ({ { "op2.on", 1 }, { "op1.from2", 40 }, { "op2.feedback", 30 }, { "unison", copies }, { "unisonDetune", 20 } });
        return play (*device, 192000, std::array { on (0, 1, 48) });
    };

    const auto one = play8 (1), eight = play8 (8);
    CHECK (one.left == one.right);
    CHECK (std::abs (20 * std::log10 (rms (eight.left, 4800, 192000) / rms (one.left, 4800, 192000))) < 1.5);
    double same = 0, left = 0, right = 0;
    for (std::size_t i = 4800; i < eight.size(); ++i)
    {
        same += (double) (eight.left[i] * eight.right[i]);
        left += (double) (eight.left[i] * eight.left[i]);
        right += (double) (eight.right[i] * eight.right[i]);
    }
    CHECK (same / std::sqrt (left * right) < 0.8);
}

TEST_CASE ("ready algorithms connect what they say and keep amounts", "[dsp][fm]")
{
    namespace p = fm::parameter;
    std::vector<float> now;
    for (auto& info : fm::parameterTable().info) now.push_back (info.defaultValue);

    for (auto& algorithm : fm::algorithms())
    {
        INFO (algorithm.name);
        CHECK (fm::findAlgorithm (algorithm.name) == &algorithm);
        CHECK (! algorithm.heard.empty());

        auto values = now;
        for (auto& change : fm::changesFor (algorithm, values)) values[(std::size_t) change.index] = change.value;
        CHECK (fm::changesFor (algorithm, values).empty());

        // Everything that is on can be heard, by itself or through others.
        fm::Graph::Inputs inputs {};
        std::uint8_t heard = 0, on = 0;
        for (int to = 0; to < fm::numOperators; ++to)
        {
            if (values[(std::size_t) p::of (to, p::isOn)] == 0.0f) continue;
            on = (std::uint8_t) (on | 1u << to);
            if (values[(std::size_t) p::of (to, p::output)] > 0.0f) heard = (std::uint8_t) (heard | 1u << to);
            for (int by = 0; by < fm::numOperators; ++by)
                if (values[(std::size_t) p::modulation (to, by)] > 0.0f) inputs[(std::size_t) to] = (std::uint8_t) (inputs[(std::size_t) to] | 1u << by);
        }
        CHECK (fm::Graph::of (inputs, heard).needed == on);
    }

    now[(std::size_t) p::of (1, p::isOn)] = 1;
    now[(std::size_t) p::modulation (0, 1)] = 71;
    for (auto& change : fm::changesFor (*fm::findAlgorithm ("two pairs"), now)) CHECK (change.index != p::modulation (0, 1));
}
