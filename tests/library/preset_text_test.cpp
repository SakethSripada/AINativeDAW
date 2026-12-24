#include "devices/Catalog.h"
#include "library/Presets.h"
#include "library/PresetWords.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace daw;

namespace
{
constexpr const char* bell = R"(chain
category = bell fm
character = dark digital
genres = plugg trap
note = C5
tags = night rain
macro1 = Tone: wavetable.osc1.modAmount 8%..35%, reverb.highCut 4kHz..14kHz
macro4 = Space: reverb.mix 0%..50%

[wavetable]
osc1.modMode = Phase
osc1.modAmount = 12%

[eq]
b1.on = On

[reverb]
decay = 3s

[eq2]
b2.on = On

[m1 lfo]
length = 1/8D
route = wavetable.filter1.cutoff 40%
route = eq2.b2.gain 10%
)";

std::string errorOf (const char* text)
{
    const auto p = presets::parse ("x", text);
    return p ? "" : p.error().message;
}

bool contains (const std::string& text, const std::string& part)    { return text.find (part) != std::string::npos; }

int fitOf (const char* text, const char* query)
{
    return presets::fit (*presets::parse ("Night Bell", text), query);
}
}

TEST_CASE ("a chain is read and written without losing anything", "[presets]")
{
    const auto p = presets::parse ("Night Bell", bell);
    REQUIRE (p);
    CHECK (p->device == "wavetable");
    CHECK (p->settings.size() == 2);
    CHECK (p->category == "bell fm");
    CHECK (p->characters == std::vector<std::string> { "dark", "digital" });
    CHECK (p->genres == std::vector<std::string> { "plugg", "trap" });
    CHECK (p->note == "C5");
    CHECK (p->deviceNames() == std::vector<std::string> { "wavetable", "eq", "reverb", "eq2" });
    REQUIRE (p->macros.size() == 2);
    CHECK (p->macros[0].targets[1] == presets::Preset::Target { "reverb", "highCut", "4kHz", "14kHz" });
    CHECK (p->macros[1].number == 4);
    REQUIRE (p->modulators.size() == 1);
    CHECK (p->modulators[0].settings.size() == 3);
    CHECK (p->toString() == bell);
}

TEST_CASE ("a preset for one device can have its own macro settings and the preset's", "[presets]")
{
    const auto p = presets::parse ("x", "device = wavetable\nmacro1 = 40%\nmacro2 = Tone: wavetable.filter1.cutoff 200Hz..2kHz\n");
    REQUIRE (p);
    CHECK (p->settings == presets::Settings { { "macro1", "40%" } });
    REQUIRE (p->macros.size() == 1);
    CHECK (p->macros[0].number == 2);
    CHECK (presets::parse ("x", juce::String (p->toString()))->toString() == p->toString());
}

TEST_CASE ("a macro can bend the way of each setting", "[presets]")
{
    const std::string text = "device = reverb\nmacro1 = Tone: reverb.mix 0%..60% curve=0.5, reverb.decay 1s..2s\n\nmix = 20%\n";
    const auto p = presets::parse ("x", juce::String (text));
    REQUIRE (p);
    CHECK (p->macros[0].targets[0] == presets::Preset::Target { "reverb", "mix", "0%", "60%", "0.5" });
    CHECK (p->macros[0].targets[1].curve.empty());
    CHECK (p->toString() == text);
}

TEST_CASE ("a wrong preset says what is wrong", "[presets]")
{
    CHECK (contains (errorOf ("chain\ncategory = bell fm\n"), "no devices"));
    CHECK (contains (errorOf ("chain\n[teapot]\n"), "doesn't have"));
    CHECK (contains (errorOf ("chain\n[eq2]\nb1.on = On\n"), "out of order"));
    CHECK (contains (errorOf ("chain\n[eq]\n[eq]\n"), "out of order"));
    CHECK (contains (errorOf ("chain\ndecay = 3s\n[reverb]\n"), "before the first device"));
    CHECK (contains (errorOf ("device = reverb\n[eq]\n"), "'chain'"));
    CHECK (contains (errorOf ("chain\nmacro1 = Tone: eq.b1.gain 0dB..3dB\n[reverb]\n"), "isn't in the preset"));
    CHECK (contains (errorOf ("chain\n[reverb]\n[m1 lfo]\nroute = eq.b1.gain 10%\n"), "isn't in the preset"));
    CHECK (! errorOf ("chain\n[reverb]\n[m1 teapot]\n").empty());
    CHECK (! errorOf ("chain\nmacro1 = Tone\n[reverb]\n").empty());
    CHECK (contains (errorOf ("chain\nmacro1 = Tone: reverb.mix 0%..60%, reverb.decay 1s..2s, reverb.mix 10%..20%\n[reverb]\n"), "Tone moves reverb.mix twice"));

    std::string many = "chain\n";
    for (int i = 1; i <= 17; ++i) many += "[eq" + (i > 1 ? std::to_string (i) : "") + "]\n";
    CHECK (contains (errorOf (many.c_str()), "at most"));
}

TEST_CASE ("no device has a setting that means something else in a preset", "[presets]")
{
    const std::set<std::string_view> taken { "device", "chain", "category", "character", "genres", "note", "tags" };
    for (auto& type : devices::catalog())
        for (auto& p : type.create()->parameters())
        {
            INFO (type.id << "." << p.id);
            CHECK (! taken.contains (p.id));
        }
}

TEST_CASE ("only known words sort a preset", "[presets]")
{
    CHECK (presets::checkWords (*presets::parse ("x", bell)));
    CHECK (presets::checkWords (*presets::parse ("x", "device = drum")));
    for (auto* wrong : { "device = drum\ncategory = teapot", "device = drum\ncategory = drum teapot", "device = drum\ncharacter = purple", "device = drum\ngenres = polka" })
        CHECK (! presets::checkWords (*presets::parse ("x", wrong)));
}

TEST_CASE ("a search knows other words for a thing", "[presets]")
{
    CHECK (fitOf ("device = drum\ncategory = drum hat", "hihat") > 0);
    CHECK (fitOf ("device = drum\ncategory = drum hat", "hi-hats") > 0);
    CHECK (fitOf ("device = drum\ncategory = drum hat", "snare") == 0);
    CHECK (fitOf ("device = wavetable\ncategory = bass detuned", "reese") > 0);
    CHECK (fitOf ("device = wavetable\ncategory = keys electric piano", "ep") > 0);
    CHECK (fitOf (bell, "bells for trap") > 0);
    CHECK (fitOf (bell, "genre=trap") > 0);
    CHECK (fitOf (bell, "category=trap") == 0);
    CHECK (fitOf (bell, "device=reverb") > 0);          // anywhere in the chain
    CHECK (fitOf (bell, "") > 0);

    // The whole name counts more than a part of it, and that more than a tag.
    CHECK (fitOf (bell, "night bell") > fitOf (bell, "night"));
    CHECK (fitOf (bell, "night") > fitOf (bell, "rain"));
}

TEST_CASE ("a search takes the titles of categories and names of two words", "[presets]")
{
    CHECK (fitOf ("device = wavetable\ncategory = bass sub", "basses") > 0);
    CHECK (fitOf ("device = wavetable\ncategory = vocal choir", "voices") > 0);
    CHECK (fitOf ("device = wavetable\ncategory = fx zap", "risers and hits") > 0);
    CHECK (fitOf ("device = tune\ncategory = voice tune", "vocals") > 0);
    CHECK (fitOf ("device = bass808\ncategory = bass 808\ngenres = hiphop", "hip hop bass") > 0);
    CHECK (fitOf ("device = bass808\ncategory = bass 808\ngenres = trap", "hip hop bass") == 0);
    CHECK (fitOf ("device = bass808\ncategory = bass 808\ngenres = futurebass", "future bass") > 0);
    CHECK (fitOf ("device = drum\ncategory = drum kick\ngenres = dnb", "drum and bass kick") > 0);
    CHECK (fitOf ("device = drum\ncategory = drum kick\ncharacter = lofi", "lo-fi kick") > 0);

    // A reverb comes before an instrument that has one in its chain.
    CHECK (fitOf ("device = reverb\ncategory = space hall", "reverb") > fitOf (bell, "reverb"));

    // Where nothing has all the words, some of them still count.
    const auto sub = *presets::parse ("Deep", "device = wavetable\ncategory = bass sub\ncharacter = deep");
    CHECK (presets::fit (sub, "warm sub") == 0);
    CHECK (presets::partialFit (sub, "warm sub") > 0);
    CHECK (presets::partialFit (sub, "zither") == 0);
    CHECK_FALSE (presets::closest ("warm sub").empty());
    CHECK (presets::shownWord ("rnb") == "R&B");
    CHECK (presets::shownWord ("trap") == "trap");
}
