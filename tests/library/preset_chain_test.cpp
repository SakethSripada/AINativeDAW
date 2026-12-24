#include "EngineFixture.h"
#include "commands/Query.h"
#include "devices/Catalog.h"
#include "devices/DevicePlugin.h"
#include "library/Presets.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct ChainFixture : test::EngineFixture
{
    Session session { newProject() };

    /** What it says, or what went wrong. */
    std::string run (const std::string& script, bool isAgent = false)
    {
        Session::ScriptOptions options;
        if (isAgent) options.mayUseFile = [] (const juce::File&) { return false; };
        const auto outcome = session.run (script, options);
        if (! outcome) return "error: " + outcome.error().message;
        std::string notices;
        for (auto& n : outcome->notices) notices += n + "\n";
        return notices;
    }

    std::string chain (int track = 1)
    {
        std::string text;
        for (auto* d : session.project().devicesOn ({ Kind::track, track }))
            text += (text.empty() ? "" : " ") + std::string (dynamic_cast<const devices::DevicePlugin*> (d)->type()->id) + std::to_string (Project::numberOf (d->state));
        return text;
    }

    void put (const std::string& name, const std::string& text)
    {
        auto p = presets::parse (name, juce::String (text));
        REQUIRE (p);
        REQUIRE (presets::save (*p, true));
    }

    static presets::Preset saved (const std::string& name, const std::string& device)
    {
        auto p = presets::find (name, device);
        REQUIRE (p);
        return *p;
    }

    void addFilterChain()
    {
        put ("Test Chain", "chain\ncategory = fx zap\nmacro1 = Tone: drum.brightness -20%..50%\n[drum]\nmodel = Snare\n[saturator]\ndrive = 12dB\n[reverb]\nmix = 30%\n[m1 lfo]\nroute = reverb.mix 20%\n");
        put ("Test Pair", "chain\n[drum]\nmodel = Tom\n[eq]\nb1.on = On\n");
    }
};

bool contains (const std::string& text, const std::string& part)    { return text.find (part) != std::string::npos; }
}

TEST_CASE_METHOD (ChainFixture, "a chain loads in one step and says what isn't connected", "[presets]")
{
    addFilterChain();
    run ("t = track.add('T'); device.add(t, 'utility')");
    const auto before = chain();
    CHECK (contains (run ("device.add(t1, 'drum', preset='Test Chain')"), "not connected"));
    CHECK (chain() == "drum2 saturator3 reverb4 utility1");
    CHECK (contains (*read (session, "d3.drive"), "12dB"));
    REQUIRE (session.undo());
    CHECK (chain() == before);
    REQUIRE (session.redo());
    CHECK (chain() == "drum2 saturator3 reverb4 utility1");
}

TEST_CASE_METHOD (ChainFixture, "another preset replaces the chain, but nothing the user added", "[presets]")
{
    addFilterChain();
    run ("t = track.add('T'); device.add(t, 'drum', preset='Test Chain'); device.add(t, 'utility')");
    REQUIRE (chain() == "drum1 saturator2 reverb3 utility4");
    run ("preset.load(d1, 'Test Pair')");
    CHECK (chain() == "drum1 eq5 utility4");
    run ("preset.load(d1, 'Tight Snare')");
    CHECK (chain() == "drum1 utility4");
    REQUIRE (session.undo());
    CHECK (chain() == "drum1 eq5 utility4");
    REQUIRE (session.undo());
    CHECK (chain() == "drum1 saturator2 reverb3 utility4");
    CHECK (contains (*read (session, "d2.drive"), "12dB"));

    // Something in between ends the chain.
    run ("device.move(d4, after=d1)");
    REQUIRE (chain() == "drum1 utility4 saturator2 reverb3");
    run ("preset.load(d1, 'Tight Snare')");
    CHECK (chain() == "drum1 utility4 saturator2 reverb3");
}

TEST_CASE_METHOD (ChainFixture, "a chain sounds the same after it was saved and loaded", "[presets]")
{
    addFilterChain();
    run ("t = track.add('A'); clip.add(t, at=1, len=1bar, notes='1:4'); device.add(t, 'drum', preset='Test Chain')");
    CHECK (run ("d1.snap = 90%; d3.decay = 0.6s") == "");
    const auto first = renderAudio (session.project());
    CHECK (contains (run ("preset.save(d1, 'Mine', category='drum snare', character='hard short', genres='trap', note='C2')"), "3 devices"));

    const auto p = saved ("Mine", "drum");
    CHECK (p.category == "drum snare");
    CHECK (p.characters == std::vector<std::string> { "hard", "short" });
    CHECK (p.deviceNames() == std::vector<std::string> { "drum", "saturator", "reverb" });
    CHECK (p.macros.size() == 1);
    CHECK (p.modulators.size() == 1);

    run ("track.delete(t1); t = track.add('B'); clip.add(t, at=1, len=1bar, notes='1:4'); device.add(t, 'drum', preset='Mine')");
    const auto second = renderAudio (session.project());
    REQUIRE (first.getNumSamples() == second.getNumSamples());
    REQUIRE (first.getMagnitude (0, first.getNumSamples()) > 0.05f);
    float difference = 0;
    for (int i = 0; i < first.getNumSamples(); ++i) difference = std::max (difference, std::abs (first.getSample (0, i) - second.getSample (0, i)));
    CHECK (difference < 1.0e-4f);
}

TEST_CASE_METHOD (ChainFixture, "devices can be named to save them as a chain", "[presets]")
{
    addFilterChain();
    run ("t = track.add('T'); device.add(t, 'drum'); device.add(t, 'eq'); device.add(t, 'eq'); device.add(t, 'delay'); u = track.add('U'); device.add(u, 'eq')");
    CHECK (contains (run ("preset.save([d3, d1], 'Two of them')"), "2 devices"));
    CHECK (saved ("Two of them", "drum").deviceNames() == std::vector<std::string> { "drum", "eq" });
    CHECK (contains (run ("preset.save([d1, d5], 'Apart')"), "one track"));
    CHECK (contains (run ("preset.save([d1, d1], 'Twice')"), "twice"));
    CHECK (contains (run ("preset.save(d1, 'Word', category='teapot')"), "error"));
    CHECK (contains (run ("preset.save(d1, 'Note', note='H9')"), "not a note"));

    // Without the reverb that a modulator moves, the rest can't be kept.
    run ("v = track.add('V'); device.add(v, 'drum', preset='Test Chain')");
    REQUIRE (chain (3) == "drum6 saturator7 reverb8");
    CHECK (run ("device.delete(d8)") == "");
    CHECK (contains (run ("preset.save(d6, 'Shorter')"), "left out"));
    CHECK (saved ("Shorter", "drum").macros.empty());
}

TEST_CASE_METHOD (ChainFixture, "a chain that can't be used changes nothing", "[presets]")
{
    put ("Broken", "chain\n[drum]\nmodel = Snare\n[reverb]\ndecay = teapot\n");
    put ("Two players", "chain\n[drum]\n[wavetable]\n");
    run ("t = track.add('T'); device.add(t, 'drum')");
    CHECK (contains (run ("preset.load(d1, 'Broken')"), "wrong decay"));
    CHECK (contains (run ("preset.load(d1, 'Two players')"), "instrument behind"));
    CHECK (chain() == "drum1");
    CHECK (contains (*read (session, "d1.model"), "Kick"));
}

TEST_CASE_METHOD (ChainFixture, "an agent loads and saves chains by the same rules", "[presets]")
{
    addFilterChain();
    run ("t = track.add('T')", true);
    run ("device.add(t1, 'drum', preset='Test Chain')", true);
    CHECK (chain() == "drum1 saturator2 reverb3");
    CHECK (contains (run ("preset.save(d1, 'Test Chain')", true), "already has a preset"));
    CHECK (contains (run ("preset.save(d1, 'Agent chain')", true), "3 devices"));
}
