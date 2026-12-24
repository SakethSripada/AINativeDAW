#include "commands/SessionFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::test;
using commands::help;

namespace
{
struct Fixture : SessionFixture
{
    std::string noticesOf (const std::string& script)
    {
        std::string all;
        for (auto& n : run (script).notices) all += n + "\n";
        return all;
    }
};
}

TEST_CASE_METHOD (Fixture, "devices are found by what people call them", "[commands]")
{
    CHECK (contains (help ("chorus"), "modulation: Chorus, ensemble"));
    CHECK (contains (help ("flanger"), "type = Flanger"));
    CHECK (contains (help ("bitcrusher"), "crush: "));
    CHECK (contains (help ("noise gate"), "gate: "));
    CHECK (contains (help ("ducking"), "compressor: "));
    CHECK (contains (help ("multiband compressor"), "multiband: "));

    const auto sidechain = help ("sidechain");
    CHECK (contains (sidechain, "compressor: "));
    CHECK (contains (sidechain, "device.sidechain: Track that"));
    CHECK (contains (help ("compressor"), "d1.sidechain = 'Kick'"));
    CHECK_FALSE (contains (help ("saturator"), "sidechain"));

    // Words that already mean something keep their meaning.
    CHECK (contains (help ("clip"), "clip properties:"));
    CHECK (contains (help ("reverb"), "decay"));

    run ("t = track.add('Keys')");
    const auto error = errorFrom ("device.add(t1, 'flanger')");
    CHECK (contains (error, "modulation does this, see help('flanger')"));
    CHECK (contains (errorFrom ("device.add(t1, 'nothing like it')"), "those are bass808"));
}

TEST_CASE_METHOD (Fixture, "a connection to a filter that is off says so", "[commands][synth]")
{
    run ("t = track.add('Keys'); d = device.add(t, 'wavetable'); d.filter1.on = Off; d.filter2.on = On");
    CHECK (contains (noticesOf ("device.connect(d1, 'LFO 1', 'filter1.cutoff', 1oct)"), "nothing moves yet, because d1.filter1.on is off"));
    CHECK (noticesOf ("device.connect(d1, 'LFO 1', 'filter2.cutoff', 1oct)").empty());
    CHECK (noticesOf ("device.connect(d1, 'LFO 1', 'pitch', 1st)").empty());
}

TEST_CASE_METHOD (Fixture, "splits that are out of order are read as they are used", "[commands]")
{
    run ("t = track.add('Mix'); d = device.add(t, 'multiband'); d.bands = 3");
    CHECK_FALSE (contains (get ("d1"), "splits in use"));
    run ("d1.split1 = 3000; d1.split2 = 500");
    CHECK (contains (get ("d1"), "splits in use, kept in order: 3000Hz, 3780Hz"));
}

TEST_CASE_METHOD (Fixture, "a preset for a sidechain asks for one", "[commands]")
{
    CHECK (contains (noticesOf ("t = track.add('Pad'); device.add(t, 'gate', preset='Make Room')"), "d1.sidechain = "));
    run ("k = track.add('Kick'); d1.sidechain = k");
    CHECK (noticesOf ("preset.load(d1, 'Make Room')").empty());
    CHECK (noticesOf ("device.add(t1, 'gate', preset='Tight Drums')").empty());
}
