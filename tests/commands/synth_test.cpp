#include "SessionFixture.h"
#include "commands/DeviceCommands.h"
#include "devices/Catalog.h"
#include "devices/DevicePlugin.h"
#include "devices/TableFile.h"
#include "dsp/devices/wavetable/WavetableDevice.h"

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

TEST_CASE_METHOD (test::SessionFixture, "a table is saved to a file and read from it again", "[commands][synth]")
{
    const auto folder = juce::File::createTempFile ("tables");
    folder.createDirectory();
    const auto path = [&] (const char* name) { return folder.getChildFile (name).getFullPathName().toStdString(); };
    const auto playing = [&] (int device)
    {
        auto& plugin = dynamic_cast<devices::DevicePlugin&> (*session.project().device (device));
        devices::waitForSamples (session.project().edit());
        return dynamic_cast<dsp::WavetableDevice&> (*plugin.processor()).userTable (0);
    };

    run ("p = track.add('Pad'); d = device.add(p, 'wavetable'); d.osc1.formula = 'partials 12: 1/h^(2-x)'");
    run ("device.saveTable(d1, '" + path ("one.wav") + "')");
    run ("device.set(d1, 'osc1.file=" + path ("one.wav") + "')");
    const auto written = dsp::tableFromFormula ("partials 12: 1/h^(2-x)").table, read = playing (1);
    REQUIRE (read != nullptr);
    REQUIRE (read->numFrames() == 12);

    // Cycles of 512 samples would be taken for two of 2048 if the file didn't say what it holds.
    std::string error;
    CHECK (devices::readTableFile (path ("one.wav"), error).cycleLength == 2048);
    CHECK (error.empty());

    // Every harmonic that can be heard keeps its level within 0.05 dB.
    const auto a = dsp::audioFromTable (*written), b = dsp::audioFromTable (*read);
    for (std::size_t frame : { 0, 5, 11 })
    {
        const auto x = dsp::Wavetable::analyze (std::span (a).subspan (frame * 2048, 2048)), y = dsp::Wavetable::analyze (std::span (b).subspan (frame * 2048, 2048));
        for (std::size_t h = 1; h < 30; ++h) CHECK (std::abs (20 * std::log10 (std::abs (y[h]) / std::abs (x[h]))) < 0.05);
    }

    SECTION ("a built-in table is saved like one's own")
    {
        run ("device.set(d1, 'osc2.table=Sync lead'); device.saveTable(d1, '" + path ("two.wav") + "', 2)");
        CHECK (dsp::tableFromAudio (devices::readTableFile (path ("two.wav"), error)).table->numFrames() == 32);
    }

    SECTION ("mistakes are named")
    {
        CHECK (contains (errorFrom ("d1.osc1.formula = 'partials: 1/k'"), "character"));
        CHECK (contains (errorFrom ("device.saveTable(d1, '" + path ("three.mp3") + "')"), ".wav"));
        CHECK (contains (errorFrom ("device.saveTable(d1, '" + path ("nowhere/three.wav") + "')"), "no folder"));

        commands::Session::ScriptOptions agent;
        agent.mayUseFile = [&] (const juce::File& f) { return f.isAChildOf (folder); };
        CHECK (contains (errorFrom ("device.saveTable(d1, '" + path ("one.wav") + "')", agent), "already a file"));
        CHECK (contains (errorFrom ("device.saveTable(d1, '/tmp/elsewhere.wav')", agent), "may not use files"));
    }

    folder.deleteRecursively();
}

TEST_CASE ("help on the synth is told in parts that are short", "[commands][synth]")
{
    const auto whole = commands::helpForDevice ("wavetable");
    INFO (whole);
    CHECK (whole.size() < 2500);
    CHECK (whole.find ("parts: main, connections, filter, filter1 to filter2, env1 to env4, lfo1 to lfo6, osc1 to osc2, sub, noise, osc3, sample, grain") != std::string::npos);

    for (auto* part : { "main", "connections", "osc1", "osc2", "osc3", "sample", "grain", "sub", "noise", "filter1", "env1", "lfo1", "osc1.table", "osc1.formula", "filter1.type" })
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
