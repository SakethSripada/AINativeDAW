#include "FmTests.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
/** Lets a while pass, in blocks of any size, and adds what comes out. */
void go (Processor& device, std::vector<float>& audio, std::size_t length, int blockSize = 512, std::span<const NoteEvent> events = {})
{
    Stereo part (length);
    run (device, part, blockSize, events);
    audio.insert (audio.end(), part.left.begin(), part.left.end());
}

double largestDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    double largest = 0;
    for (std::size_t i = 0; i < a.size(); ++i) largest = std::max (largest, (double) std::abs (a[i] - b[i]));
    return largest;
}

/** The time in seconds after which nothing louder than -80 dB comes any more. */
double lastHeard (const std::vector<float>& audio, std::size_t from)
{
    std::size_t last = from;
    for (std::size_t i = from; i < audio.size(); ++i) if (std::abs (audio[i]) > 1.0e-4f) last = i;
    return (double) (last - from) / 48000.0;
}
}

TEST_CASE ("circles of operators sound the same at every block size while they move", "[dsp][fm]")
{
    for (float amount : { 35.0f, 60.0f, 100.0f })
    {
        const auto at = [&] (int blockSize)
        {
            auto device = fmSynth ({ { "op2.on", 1 }, { "op1.from2", amount }, { "op2.from1", amount }, { "op1.feedback", amount }, { "lfo1.rate", 5 } });
            setText (*device, "connections", "LFO 1 > pitch 1st, LFO 2 > op1.level 6dB, LFO 2 > op2.level 6dB");
            device->reset();
            std::vector<float> audio;
            go (*device, audio, 48000, blockSize, std::array { on (0, 1, 48) });
            return audio;
        };

        INFO ("amount " << amount);
        const auto usual = at (512);
        CHECK (largestDifference (at (441), usual) < 1.0e-5);
        CHECK (largestDifference (at (17), usual) < 1.0e-5);
    }
}

TEST_CASE ("a bend before a note doesn't depend on the block size", "[dsp][fm]")
{
    NoteEvent bend;
    bend.type = Type::pitchBend;
    bend.sampleOffset = 100;
    bend.bendSemitones = 12;
    const auto at = [&] (int blockSize)
    {
        auto device = fmSynth ({});
        std::vector<float> audio;
        go (*device, audio, 8192, blockSize, std::array { bend, on (1000, 1, 60) });
        return audio;
    };
    CHECK (largestDifference (at (4096), at (32)) < 1.0e-5);
}

TEST_CASE ("no key is stuck when the play mode changes under it", "[dsp][fm]")
{
    for (float mode : { 1.0f, 2.0f })
    {
        auto device = fmSynth ({ { "op1.release", 0.02f } });
        std::vector<float> audio;
        go (*device, audio, 4800, 512, std::array { on (0, 1, 60), on (100, 2, 64), on (200, 3, 67) });
        set (*device, "mode", mode);
        go (*device, audio, 48000, 512, std::array { off (0, 3), off (1000, 2), off (2000, 1) });
        CHECK (device->meterValue (0) == 0.0f);
        CHECK (rms (audio, 40000, 52800) < 1.0e-6);
    }
}

TEST_CASE ("an operator that is turned down for a moment goes on in its envelope", "[dsp][fm]")
{
    const auto after = [] (bool isTurnedDown)
    {
        auto device = fmSynth ({ { "op1.release", 3 } });
        std::vector<float> audio;
        go (*device, audio, 9600, 512, std::array { on (0, 1, 60), off (4800, 1) });
        if (isTurnedDown) set (*device, "op1.output", 0);
        go (*device, audio, 19200);
        set (*device, "op1.output", 100);
        go (*device, audio, 9600);
        return rms (audio, audio.size() - 4800, audio.size());
    };
    CHECK (std::abs (after (true) / after (false) - 1) < 0.03);
}

TEST_CASE ("the tail covers releases that connections make longer, and filters that ring", "[dsp][fm]")
{
    struct Case { std::string_view connections; std::vector<Setting> settings; };
    const Case cases[] {
        { "Velocity > op1.release x32", { { "op1.release", 0.05f } } },
        { "Velocity > times 300%", { { "op1.release", 0.05f } } },
        { "", { { "op1.release", 0.001f } } },
        { "", { { "op1.release", 0.05f }, { "filter1.on", 1 }, { "filter1.cutoff", 100 }, { "filter1.resonance", 100 }, { "filter1.type", 0 } } },
        { "", { { "op1.release", 0.01f }, { "filter1.on", 1 }, { "filter1.cutoff", 100 }, { "filter1.resonance", 95 }, { "filter1.type", 1 } } }
    };

    for (auto& c : cases)
    {
        INFO (c.connections << " " << c.settings.back().id << " " << c.settings.back().value);
        auto device = fmSynth ({});
        for (auto& s : c.settings) set (*device, s.id, s.value);
        setText (*device, "connections", c.connections);
        device->reset();
        std::vector<float> audio;
        go (*device, audio, 240000, 512, std::array { on (0, 1, 48), off (24000, 1) });
        CHECK (lastHeard (audio, 24000) <= device->tailSeconds());
        CHECK (device->tailSeconds() < 4);
    }
}

TEST_CASE ("a filter that whistles ends with the note", "[dsp][fm]")
{
    const auto example = fmSynth ({});
    const auto types = example->parameters()[indexOf (*example, "filter1.type")].choices;
    for (std::size_t type = 0; type < types.size(); ++type)
    {
        INFO (types[type]);
        auto device = fmSynth ({ { "op1.release", 0.05f }, { "filter1.on", 1 }, { "filter1.type", (float) type }, { "filter1.cutoff", 800 }, { "filter1.resonance", 100 } });
        std::vector<float> audio;
        go (*device, audio, 144000, 512, std::array { on (0, 1, 48), off (4800, 1) });
        CHECK (device->meterValue (0) == 0.0f);
    }
}

TEST_CASE ("a loop that is switched on while the note is held starts right away", "[dsp][fm]")
{
    auto device = fmSynth ({ { "op1.decay", 0.05f }, { "op1.break", -40 }, { "op1.slope", 0.05f }, { "op1.sustain", -40 } });
    std::vector<float> audio;
    go (*device, audio, 24000, 512, std::array { on (0, 1, 60) });
    CHECK (rms (audio, 19200, 24000) < 0.01);
    set (*device, "op1.loop", 1);
    go (*device, audio, 24000);
    CHECK (rms (audio, 28800, 48000) > 0.05);
}
