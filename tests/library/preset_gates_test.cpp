#include "PresetGates.h"
#include "commands/PresetSound.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"
#include "library/PresetWords.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace daw;
using test::Failure;

namespace
{
/** What fails, and may until it is repaired. A gate that passes again has to leave the list. */
const std::vector<Failure>& knownFailures()
{
    static const std::vector<Failure> list;
    return list;
}

void checkFactory (const std::set<std::string>& categories)
{
    std::vector<presets::Preset> list;
    std::set<std::string> paths;

    for (auto& p : presets::all())
        if (p.isFactory && categories.contains (presets::categoryOf (p)))
        {
            // Sound packs are made by tools/sounds and named by DAW_SOUNDS, and most machines that run the tests have none.
            if (const auto missing = presets::missingSound (p); ! missing.empty())
            {
                WARN (p.name << " isn't measured: " << missing);
                continue;
            }

            list.push_back (p);
            paths.insert (test::pathOf (p));
        }

    REQUIRE (list.size() >= 10);
    std::set<std::pair<std::string, std::string>> known, failed;
    for (auto& k : knownFailures()) if (paths.contains (k.preset)) known.insert ({ k.preset, k.gate });

    for (auto& report : test::checkAll (list, 2))
        for (auto& f : report.failures)
        {
            failed.insert ({ f.preset, f.gate });
            if (known.contains ({ f.preset, f.gate })) continue;
            UNSCOPED_INFO (f.preset << ", " << f.gate << ": " << f.reason);
            CHECK (false);
        }

    for (auto& [preset, gate] : known)
    {
        INFO (preset << " passes the gate " << gate << " now, so it can leave the list");
        CHECK (failed.contains ({ preset, gate }));
    }
}

presets::Preset preset (const std::string& name, const std::string& text)
{
    auto p = presets::parse (name, juce::String (text));
    REQUIRE (p);
    return *p;
}

std::string gatesFailedBy (const test::GateReport& report)
{
    std::set<std::string> gates;
    for (auto& f : report.failures) gates.insert (f.gate);
    std::string text;
    for (auto& g : gates) text += (text.empty() ? "" : " ") + g;
    return text;
}

std::string gatesFailedBy (const std::string& text)     { return gatesFailedBy (test::checkPreset (preset ("Bad one", text))); }

/** A plain lead with nothing wrong. The bad examples are this with one mistake. */
const std::string words = "character = clean\ngenres = trap\n", leadWords = "category = lead mono\n" + words,
                  leadSettings = "osc1.position = 66.7%\nmode = Mono\nenv1.release = 0.05s\n",
                  quietLead = "device = wavetable\n" + leadWords + leadSettings, lead = quietLead + "level = -5.7dB\n";
}

TEST_CASE ("factory basses, leads and brass pass the gates", "[presets][gates]")            { checkFactory ({ "bass", "lead", "brass", "vocal" }); }
TEST_CASE ("factory plucks, bells and keys pass the gates", "[presets][gates]")             { checkFactory ({ "pluck", "bell", "keys", "chords" }); }
TEST_CASE ("factory pads, textures and effect sounds pass the gates", "[presets][gates]")   { checkFactory ({ "pad", "strings", "texture", "film", "fx" }); }
TEST_CASE ("factory drums pass the gates", "[presets][gates]")                              { checkFactory ({ "drum" }); }
TEST_CASE ("factory effects pass the gates", "[presets][gates]")                            { checkFactory ({ "mix", "voice", "tone", "dynamics", "drive", "space", "echo", "motion", "modulation", "stereo" }); }

TEST_CASE ("the chain for singers who hear themselves is quick and cheap", "[presets][vocal]")
{
    const auto& list = presets::all();
    const auto found = std::ranges::find (list, "Hear Yourself", &presets::Preset::name);
    REQUIRE (found != list.end());
    auto sound = commands::PresetSound::create (*found);
    REQUIRE (sound);
    const double ms = 1000.0 * sound->latencySamples() / commands::PresetSound::sampleRate;
    (void) sound->process ({ std::vector<float> (480000, 0.1f), std::vector<float> (480000, 0.1f) });
    INFO (ms << " ms, " << sound->cost() * 100 << " % of a core");
    CHECK (ms < 15.0);
    CHECK (sound->cost() < 0.10);               // about 2 % when nothing else runs
}

TEST_CASE ("factory note effects pass the gates", "[presets][gates]")                       { checkFactory ({ "notes" }); }

TEST_CASE ("no preset is without a category that the gates look at", "[presets][gates]")
{
    for (auto& p : presets::all())
        if (p.isFactory)
        {
            INFO (test::pathOf (p));
            CHECK (presets::findCategory (p.category) != nullptr);
        }
}

TEST_CASE ("every gate stops the mistake it is there for", "[presets][gates]")
{
    const std::string bass = "device = wavetable\ncategory = bass sub\n" + words + "osc1.position = 100%\nmode = Mono\nenv1.release = 0.05s\n";
    REQUIRE (gatesFailedBy (lead) == "");
    REQUIRE (gatesFailedBy (bass + "level = -1.8dB\n") == "");

    CHECK (gatesFailedBy (quietLead + "level = -12dB\n") == "level");
    CHECK (gatesFailedBy (lead + "osc1.fine = 30ct\n") == "tuning");
    CHECK (gatesFailedBy (quietLead + "level = -7.5dB\nvelocity = 0%\n") == "velocity");
    CHECK (gatesFailedBy (bass + "osc1.octave = 2\nlevel = -5.8dB\n") == "sub");
    CHECK (gatesFailedBy (lead + "env1.release = 30s\n").find ("end") != std::string::npos);
    CHECK (gatesFailedBy (quietLead + "level = -1.1dB\nfilter1.on = On\nfilter1.type = High pass 24\nfilter1.cutoff = 800Hz\n") == "range");
    CHECK (gatesFailedBy ("chain\n" + leadWords + "[wavetable]\n" + leadSettings + "level = -5.7dB\n[utility]\ninvertLeft = On\n") == "mono");
    CHECK (gatesFailedBy (lead + "macro1 = Tone: wavetable.osc2.level -20dB..0dB\n") == "macros");         // the oscillator is off
    CHECK (gatesFailedBy (lead + "macro1 = Tone: wavetable.level -20dB..0dB\n") == "macros");              // only louder
    CHECK (gatesFailedBy ("chain\n" + leadWords + "macro1 = Tone: wavetable.osc1.position 0%..100%, wavetable.level -10dB..0.8dB\nmacro2 = Dirt: saturator.drive 0dB..20dB, saturator.output -5dB..4dB\n[wavetable]\n"
                          + leadSettings + "level = -5.7dB\n[saturator]\ndrive = 6dB\n") == "together");       // each is fine by itself
    CHECK (gatesFailedBy ("device = wavetable\ncategory = lead mono\ncharacter = wide\ngenres = trap\n" + leadSettings + "level = -5.7dB\n") == "wide");
    CHECK (gatesFailedBy (lead + "osc1.teapot = 3\n") == "text");
    CHECK (gatesFailedBy ("device = wavetable\n" + leadSettings + "level = -5.7dB\n") == "text");

    // Clipping only the taller side of a deep wave leaves DC, and a gate without a fade under a steady sound clicks.
    CHECK (gatesFailedBy ("chain\ncategory = fx impact\n" + words + "[wavetable]\nosc1.octave = -2\n[limiter]\ngain = 30dB\n").find ("dc") != std::string::npos);
    CHECK (gatesFailedBy ("device = timegate\ncategory = tone character\ncharacter = pulsing\npattern = 12\nfade = 0.2ms\n") == "clicks");
    CHECK (gatesFailedBy ("device = eq\ncategory = tone boost\ncharacter = clean\n") == "effect");

    const std::string arp = "device = arp\ncategory = notes arp\ncharacter = clean\n";
    CHECK (gatesFailedBy (arp) == "");
    CHECK (gatesFailedBy (arp + "hold = On\n") == "end");
    CHECK (gatesFailedBy (arp + "rate = 1/64\npattern = c*8\n") == "busy");
    CHECK (gatesFailedBy ("device = humanize\ncategory = notes feel\ncharacter = clean\ntime = 0ms\nvelocity = 0\n") == "effect");
    CHECK (gatesFailedBy ("device = arp\ncategory = tone boost\ncharacter = clean\n") == "text");
}

TEST_CASE ("presets that sound alike or aren't what they say are found", "[presets][gates]")
{
    const auto twins = test::checkAll ({ preset ("One", lead), preset ("Two", lead + "osc1.fine = 2ct\n"), preset ("Other", lead + "osc2.on = On\nosc2.octave = 2\nosc2.position = 0%\n") }, 2);
    CHECK (gatesFailedBy (twins[0]) == "");
    CHECK (gatesFailedBy (twins[1]) == "distinct");
    CHECK (gatesFailedBy (twins[2]).find ("distinct") == std::string::npos);

    const auto as = [] (const char* character, const char* cutoff)
    {
        return preset (character, "device = wavetable\ncategory = lead mono\ngenres = trap\ncharacter = " + std::string (character) + "\nmode = Mono\nfilter1.on = On\nfilter1.cutoff = " + cutoff + "\n");
    };
    const auto wrongWords = [] (const test::GateReport& r) { return gatesFailedBy (r).find ("words") != std::string::npos; };
    const auto liars = test::checkAll ({ as ("bright", "300Hz"), as ("clean", "2kHz"), as ("dark", "15kHz") }, 2);
    const std::string arp = "device = arp\ncategory = notes arp\ncharacter = clean\n";
    const auto arps = test::checkAll ({ preset ("One", arp), preset ("Two", arp + "gate = 50%\n"), preset ("Other", arp + "order = Down\n") }, 1);
    CHECK (gatesFailedBy (arps[1]) == "distinct");
    CHECK (gatesFailedBy (arps[2]) == "");

    CHECK (wrongWords (liars[0]));
    CHECK (! wrongWords (liars[1]));
    CHECK (wrongWords (liars[2]));

    const auto honest = test::checkAll ({ as ("dark", "300Hz"), as ("clean", "2kHz"), as ("bright", "15kHz") }, 2);
    CHECK (! wrongWords (honest[0]));
    CHECK (! wrongWords (honest[2]));
}
