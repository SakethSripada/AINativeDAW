#include "SessionFixture.h"
#include "commands/DeviceCommands.h"
#include "devices/Catalog.h"

using namespace daw;

/** What scripts and agents do inside a synth: connecting, disconnecting and reading about its parts. */
TEST_CASE_METHOD (test::SessionFixture, "connections of a synth are made, changed and removed by name", "[commands][synth]")
{
    run ("p = track.add('Pad'); d = device.add(p, 'wavetable'); device.connect(d, 'LFO 1', 'filter1.cutoff', 2oct)");
    CHECK (contains (get ("d1.connections"), "LFO 1 > filter1.cutoff 2oct"));

    run ("device.connect(d1, 'env2', 'pitch', -12st, via='Velocity', curve=30%)\ndevice.connect(d1, 'LFO 1', 'env1.decay', x4)");
    CHECK (contains (get ("d1.connections"), "LFO 1 > filter1.cutoff 2oct, Envelope 2 > pitch -12st via Velocity curve 30%, LFO 1 > env1.decay x4"));

    SECTION ("the same source and target again changes the amount, and undoes how far it was scaled")
    {
        run ("d1.mod1.amount = 50%");
        run ("device.connect(d1, 'LFO 1', 'filter1.cutoff', -1oct)");
        CHECK (contains (get ("d1.connections"), "LFO 1 > filter1.cutoff -1oct, Env"));
        CHECK (contains (get ("d1.mod1.amount"), "100%"));
    }

    SECTION ("removing one leaves the others in their places, and the free place is used next")
    {
        run ("device.disconnect(d1, 'Envelope 2')");
        CHECK (contains (get ("d1.connections"), "LFO 1 > filter1.cutoff 2oct,, LFO 1 > env1.decay x4"));
        run ("device.connect(d1, 'Macro 1', 'osc1.position', 40%)");
        CHECK (contains (get ("d1.connections"), "2oct, Macro 1 > osc1.position 40%, LFO 1"));
        run ("device.disconnect(d1, 'LFO 1', 'env1.decay')");
        CHECK (contains (get ("d1.connections"), "2oct, Macro 1 > osc1.position 40%"));
        run ("device.disconnect(d1)");
        CHECK (! contains (get ("d1.connections"), ">"));
    }

    SECTION ("mistakes say what would be right")
    {
        CHECK (contains (errorFrom ("device.connect(d1, 'LFO 9', 'pitch', 1st)"), "LFO 6"));
        CHECK (contains (errorFrom ("device.connect(d1, 'LFO 1', 'osc1.table', 1)"), "help('wavetable connections')"));
        CHECK (contains (errorFrom ("device.connect(d1, 'LFO 1', 'filter1.cutoff', 300Hz)"), "2oct"));
        CHECK (contains (errorFrom ("device.disconnect(d1, 'Macro 8')"), "no such connection"));
        CHECK (contains (errorFrom ("u = device.add(Pad, 'utility'); device.connect(u, 'LFO 1', 'gain', 1dB)"), "not a synth"));
    }
}

TEST_CASE ("help on the synth is told in parts that are short", "[commands][synth]")
{
    const auto whole = commands::helpForDevice ("wavetable");
    INFO (whole);
    CHECK (whole.size() < 2500);
    CHECK (whole.find ("parts: main, connections, filter, filter1 to filter2, env1 to env4, lfo1 to lfo6, osc1 to osc2, sub, noise") != std::string::npos);

    for (auto* part : { "main", "connections", "osc1", "osc2", "sub", "noise", "filter1", "env1", "lfo1", "osc1.table", "filter1.type" })
    {
        const auto text = commands::helpForDevice (std::string ("wavetable ") + part);
        INFO (text << "\n" << text.size());
        CHECK (text.size() > 100);
        CHECK (text.size() < 2000);
    }

    CHECK (commands::helpForDevice ("wavetable osc1").find ("  position 0..100% (0%)") != std::string::npos);
    CHECK (commands::helpForDevice ("wavetable connections").find ("targets in oct: filter1.cutoff") != std::string::npos);
    CHECK (commands::helpForDevice ("wavetable teapot").empty());
}
