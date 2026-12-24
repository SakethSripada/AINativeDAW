#include "modulation/ModulationFixture.h"
#include "commands/DeviceCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/PresetSound.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
constexpr const char* moving = R"(chain
macro1 = Tone: drum.brightness -20%..50%, saturator.drive 0dB..24dB
macro3 = Speed: m1.phase 0%..50%
macro4 = Space: reverb.mix 0%..60%

[drum]
model = Snare
brightness = 10%

[saturator]
drive = 12dB

[reverb]
mix = 30%

[m1 lfo]
name = Wobble
curve = 0=0 0.25=1 0.75=-1
shape = Custom
length = 1/8D
phase = 20%
route = saturator.drive -10%
route = reverb.decay 20% curve=0.5

[m2 random]
seed = 7
route = macro4.value 5%
route = m1.smooth 15%
)";

struct Fixture : test::ModulationFixture
{
    void put (const std::string& name, const std::string& text)
    {
        auto p = presets::parse (name, juce::String (text));
        if (! p) FAIL (p.error().message);
        const auto status = presets::save (*p, true);
        if (! status) FAIL (status.error().message);
    }

    static presets::Preset found (const std::string& name, const std::string& device)
    {
        auto p = presets::find (name, device);
        if (! p) FAIL (p.error().message);
        return *p;
    }

    modulation::Modulator& modulator (int number)       { return dynamic_cast<modulation::Modulator&> (*session.project().modulator (number)); }

    /** Where a macro puts a setting, from 0 to 1, if it stands at this position. */
    static float levelAt (const te::AutomatableParameter& p, const modulation::Modulator& macro, float position)
    {
        const auto a = commands::assignmentOf (p, macro);
        return juce::jlimit (0.0f, 1.0f, p.valueRange.convertTo0to1 (p.getCurrentExplicitValue()) + te::AutomatableParameter::mapModifierValue (position, a->offset, a->value, a->curve));
    }
};
}

TEST_CASE_METHOD (Fixture, "the macros and modulators of a preset come with it, in one step", "[presets][modulation]")
{
    put ("Moving", moving);
    run ("t = track.add('T')");
    const auto before = flushed();
    run ("device.add(t1, 'drum', preset='Moving')");
    CHECK_THAT (get ("t1"), ContainsSubstring ("modulators m1 Tone m2 Speed m3 Space m4 Wobble m5 Random"));
    CHECK_THAT (get ("m4"), ContainsSubstring ("shape=Custom length=1/8D phase=20%"));
    CHECK_THAT (get ("m4"), ContainsSubstring ("d3.decay +20% curve=0.5"));
    CHECK_THAT (get ("m4"), ContainsSubstring ("d2.drive -10%"));
    CHECK_THAT (get ("m5"), ContainsSubstring ("m4.smooth +15%"));
    CHECK_THAT (get ("m5"), ContainsSubstring ("m3.value +5%"));
    CHECK_THAT (get ("m3"), ContainsSubstring ("value=50% > d3.mix -30%..+30%"));
    CHECK_THAT (get ("d3"), ContainsSubstring ("mix=30%"));

    const auto after = flushed();
    REQUIRE (session.undo());
    CHECK (firstDifference (before, flushed()) == "");
    REQUIRE (session.redo());
    CHECK (firstDifference (after, flushed()) == "");
}

TEST_CASE_METHOD (Fixture, "a macro starts where the preset is and reaches both of its ends", "[presets][modulation]")
{
    put ("Probe", "device = valueprobe\nmacro1 = Tone: valueprobe.value 0.8..0.2\nvalue = 0.35\n");
    run ("t = track.add('T'); device.add(t, 'valueprobe', preset='Probe')");
    const auto valueNow = [&] { return play (0.1).back(); };
    CHECK (valueNow() == Approx (0.35f).margin (0.0002));
    CHECK_THAT (get ("m1.value"), ContainsSubstring ("75%"));
    run ("m1.value = 0%");
    CHECK (valueNow() == Approx (0.8f).margin (0.0002));
    run ("m1.value = 100%");
    CHECK (valueNow() == Approx (0.2f).margin (0.0002));

    // Saved like this, it sounds like this.
    run ("m1.value = 50%; preset.save(d1, 'Other place')");
    run ("u = track.add('U'); device.add(u, 'valueprobe', preset='Other place'); t1.mute = on");
    CHECK (valueNow() == Approx (0.5f).margin (0.0002));
    CHECK (found ("Other place", "valueprobe").settings == presets::Settings {});
    CHECK (found ("Other place", "valueprobe").macros == found ("Probe", "valueprobe").macros);
}

TEST_CASE_METHOD (Fixture, "a macro moves the settings of modulators from where they are", "[presets][modulation]")
{
    put ("Phase", "chain\nmacro1 = Start: m1.phase 0%..50%\n[valueprobe]\nvalue = 0.2\n[m1 lfo]\nshape = Saw Up\nlength = 4 bars\npolarity = Up\nsmooth = 0ms\nphase = 25%\nroute = valueprobe.value 50%\n");
    run ("t = track.add('T'); device.add(t, 'valueprobe', preset='Phase')");
    const auto first = play (0.2);
    run ("mod.delete(m1)");
    CHECK (largestDifference (first, play (0.2)) < 1.0e-4f);
}

TEST_CASE_METHOD (Fixture, "a preset is the same after it was loaded and saved", "[presets][modulation]")
{
    put ("Moving", moving);
    run ("t = track.add('T'); device.add(t, 'drum', preset='Moving')");
    run ("preset.save(d1, 'Again')");
    const auto was = found ("Moving", "drum"), is = found ("Again", "drum");
    CHECK (is.macros == was.macros);
    CHECK (is.modulators.size() == was.modulators.size());
    CHECK (is.toString() == was.toString());
}

TEST_CASE_METHOD (Fixture, "what was added by hand is saved too", "[presets][modulation]")
{
    run ("t = track.add('T'); d = device.add(t, 'drum'); r = device.add(t, 'reverb'); u = track.add('U'); f = device.add(u, 'filter')\n"
         "a = mod.add(t, macro, 'Grit: more'); mod.route(a, d.brightness, 40%); mod.route(a, f.cutoff, 10%); a.value = 50%\n"
         "b = mod.add(t, follower); b.source = u; mod.route(b, r.mix, 20%)\n"
         "c = mod.add(u, lfo); mod.route(c, r.mix, 10%)\n"
         "e = mod.add(t, lfo); mod.route(e, t.vol, 10%)");
    const auto notices = run ("preset.save([d1, d2], 'By hand')").notices;
    const auto all = std::accumulate (notices.begin(), notices.end(), std::string(), [] (auto text, auto& n) { return text + n + "\n"; });
    CHECK_THAT (all, ContainsSubstring ("m2 follows another track"));
    CHECK_THAT (all, ContainsSubstring ("left out m3"));
    CHECK_THAT (all, ContainsSubstring ("outside the preset"));

    const auto p = found ("By hand", "drum");
    REQUIRE (p.macros.size() == 1);
    CHECK (p.macros[0].number == 5);
    CHECK (p.macros[0].name == "Grit  more");
    REQUIRE (p.macros[0].targets.size() == 1);
    REQUIRE (p.modulators.size() == 1);
    CHECK (p.modulators[0].settings == presets::Settings { { "route", "reverb.mix 20%" } });
    CHECK (commands::problemsOf (p).empty());
}

TEST_CASE_METHOD (Fixture, "a macro that bends its way does so after loading as well", "[presets][modulation]")
{
    run ("t = track.add('T'); d = device.add(t, 'valueprobe'); d.value = 0.1; m = mod.add(t, macro, 'Bent'); mod.route(m, d.value, 80%, curve=1); m.value = 50%; preset.save(d, 'Bent')");
    run ("u = track.add('U'); device.add(u, 'valueprobe', preset='Bent')");
    CHECK (found ("Bent", "valueprobe").macros[0].targets[0].curve == "1");
    CHECK_THAT (get ("m2.value"), ContainsSubstring ("50%"));
    CHECK (commands::problemsOf (found ("Bent", "valueprobe")).empty());

    // One that is saved while it stands elsewhere than its preset put it keeps all its bends.
    put ("Moving", moving);
    run ("v = track.add('V'); device.add(v, 'drum', preset='Moving')");
    const auto bent = get ("m3");
    run ("m3.value = 80%; preset.save(d3, 'Moved')");
    run ("w = track.add('W'); device.add(w, 'drum', preset='Moved')");
    CHECK_THAT (bent, ContainsSubstring ("curve=0.14"));
    CHECK_THAT (get ("m8"), ContainsSubstring ("value=80%"));
    CHECK_THAT (get ("m8"), ContainsSubstring ("curve=0.14"));

    for (int percent : { 0, 30, 50, 80, 100 })
    {
        const auto value = " = " + std::to_string (percent) + "%";
        run ("m1.value" + value + "; m2.value" + value + "; t1.mute = off; t2.mute = on");
        const auto was = play (0.1).back();
        run ("t1.mute = on; t2.mute = off");
        CHECK (play (0.1).back() == Approx (was).margin (0.001));
    }

    put ("Too bent", "device = valueprobe\nmacro1 = Tone: valueprobe.value 0..1 curve=3\n");
    CHECK (contains (errorFrom ("preset.load(d1, 'Too bent')"), "goes too far"));
    CHECK (commands::problemsOf (found ("Too bent", "valueprobe")).size() == 1);
}

TEST_CASE_METHOD (Fixture, "a route to the switch of a device is kept in a preset", "[presets][modulation]")
{
    run ("t = track.add('T'); d = device.add(t, 'drum'); r = device.add(t, 'reverb'); m = mod.add(t, lfo); mod.route(m, r.active, -60%)");
    CHECK (run ("preset.save([d1, d2], 'Switched')").notices.size() == 1);
    CHECK (found ("Switched", "drum").modulators[0].settings == presets::Settings { { "route", "reverb.active -60%" } });
    CHECK (commands::problemsOf (found ("Switched", "drum")).empty());
    run ("u = track.add('U'); device.add(u, 'drum', preset='Switched')");
    CHECK_THAT (get ("m2"), ContainsSubstring ("d4.active -60%"));
}

TEST_CASE_METHOD (Fixture, "a modulator without a name can be saved", "[presets][modulation]")
{
    run ("t = track.add('T'); d = device.add(t, 'drum'); m = mod.add(t, lfo, ' '); mod.route(m, d.brightness, 20%); preset.save(d, 'Nameless')");
    CHECK (found ("Nameless", "drum").modulators[0].settings == presets::Settings { { "route", "drum.brightness 20%" } });
}

TEST_CASE_METHOD (Fixture, "loading and saving say what they do", "[presets][modulation]")
{
    put ("Moving", moving);
    put ("Elsewhere", "chain\n[drum]\n[m1 follower]\nsource = t1\nroute = drum.brightness 10%\n");
    run ("t = track.add('T')");
    const auto loaded = run ("device.add(t1, 'drum', preset='Moving')");
    std::string all;
    for (auto& change : loaded.changes) all += change.toString() + "\n";
    CHECK_THAT (all, ContainsSubstring ("+ m1 \"Tone\""));
    CHECK_THAT (all, ContainsSubstring ("m3.d3.mix"));

    const auto notices = run ("device.add(t1, 'drum', preset='Elsewhere')").notices;
    REQUIRE (notices.size() == 1);
    CHECK_THAT (notices[0], ContainsSubstring ("m6 follows the track it is on"));

    const auto checked = session.run ("preset.save(d1, 'Not yet')", { "Try", "user", commands::Session::Mode::check });
    REQUIRE (checked);
    CHECK (! contains (checked->notices[0], "saved"));
}

TEST_CASE_METHOD (Fixture, "a copy of a device leaves the chain to the original", "[presets][modulation]")
{
    put ("Moving", moving);
    run ("t = track.add('T'); device.add(t, 'drum', preset='Moving')");
    run ("device.copy(d1); device.copy(d2)");
    CHECK_THAT (get ("t1"), ContainsSubstring ("d1 \"Drum Synth\" > d4 \"Drum Synth\""));
    run ("device.delete(d4)");
    run ("preset.load(d1, 'Tight Snare')");
    const auto track = get ("t1");
    CHECK (! contains (track, "d2 "));
    CHECK_THAT (track, ContainsSubstring ("d5 "));
}

TEST_CASE_METHOD (Fixture, "a new preset is free of the old one's macros on another track", "[presets][modulation]")
{
    put ("Moving", moving);
    run ("t = track.add('T'); device.add(t, 'drum', preset='Moving'); u = track.add('U')");
    run ("device.copy(d1, on=t2); device.move(d3, on=t2)");
    CHECK_THAT (get ("m1"), ContainsSubstring ("d4."));
    run ("preset.load(d4, 'Tight Snare')");
    CHECK (! contains (get ("m1"), "d4."));
    CHECK_THAT (get ("m1"), ContainsSubstring ("d1."));
    CHECK (! contains (get ("d4"), "moved"));
    run ("preset.load(d3, 'Small Room')");
    CHECK (! contains (get ("d3"), "moved"));
}

TEST_CASE_METHOD (Fixture, "another preset replaces what moved the last one", "[presets][modulation]")
{
    put ("Moving", moving);
    run ("t = track.add('T'); device.add(t, 'drum', preset='Moving'); device.add(t, 'filter')");
    run ("mod.route(m1, t1.vol, 10%); a = mod.add(t1, lfo); mod.route(a, d4.cutoff, 10%)");
    const auto before = get ("t1") + get ("modulators");

    // A device inside the chain can change its preset without losing its macro.
    run ("preset.load(d3, 'Small Room')");
    CHECK_THAT (get ("m3"), ContainsSubstring ("d3.mix -30%..+30%"));
    REQUIRE (session.undo());

    run ("preset.load(d1, 'Tight Snare')");
    CHECK_THAT (get ("t1"), ContainsSubstring ("modulators m1 Tone m6 LFO"));
    CHECK_THAT (get ("m1"), ContainsSubstring ("> t1.vol +10%"));
    CHECK (! contains (get ("m1"), "d1"));
    CHECK_THAT (get ("m6"), ContainsSubstring ("d4.cutoff +10%"));
    REQUIRE (session.undo());
    CHECK (get ("t1") + get ("modulators") == before);
}

TEST_CASE_METHOD (Fixture, "a preset with a wrong macro or route changes nothing", "[presets][modulation]")
{
    put ("Far", "chain\n[drum]\n[m1 lfo]\nroute = drum.brightness 400%\n");
    put ("Nowhere", "chain\n[drum]\n[m1 lfo]\nroute = drum.teapot 40%\n");
    put ("Fixed", "chain\n[drum]\n[m1 lfo]\nroute = m1.seed 40%\n");
    put ("Itself", "chain\n[drum]\n[m1 lfo]\nroute = m1.phase 40%\n");
    put ("Beyond", "chain\nmacro1 = Tone: drum.brightness 0%..900%\n[drum]\n");
    run ("t = track.add('T'); device.add(t, 'drum')");
    CHECK (contains (errorFrom ("preset.load(d1, 'Far')"), "too far"));
    CHECK (contains (errorFrom ("preset.load(d1, 'Nowhere')"), "teapot"));
    CHECK (contains (errorFrom ("preset.load(d1, 'Fixed')"), "can't be moved"));
    CHECK (contains (errorFrom ("preset.load(d1, 'Itself')"), "itself"));
    CHECK (contains (errorFrom ("preset.load(d1, 'Beyond')"), "wrong Tone"));

    CHECK (commands::problemsOf (found ("Nowhere", "drum")).size() == 1);
    CHECK (commands::problemsOf (found ("Fixed", "drum")).size() == 1);
}

TEST_CASE_METHOD (Fixture, "every factory macro keeps the sound of its preset and reaches its ends", "[presets][modulation]")
{
    run ("t = track.add('T')");
    float largestJump = 0, largestMiss = 0;
    int numTargets = 0;
    std::string worst;

    for (auto& preset : presets::all())
    {
        if (! preset.isFactory || preset.macros.empty() || ! presets::missingSound (preset).empty()) continue;
        INFO (preset.name);
        run ("device.add(t1, '" + preset.device + "', preset='" + preset.name + "')");
        const auto macros = session.project().modulatorsOn ({ Kind::track, 1 });
        REQUIRE (macros.size() == preset.macros.size());
        const auto names = preset.deviceNames();
        const auto devices = session.project().devicesOn ({ Kind::track, 1 });
        const auto nameOf = [&] (te::EditItemID id) { return names[(std::size_t) (std::ranges::find (devices, id, [] (auto* d) { return d->itemID; }) - devices.begin())]; };

        for (std::size_t i = 0; i < macros.size(); ++i)
        {
            auto& macro = dynamic_cast<modulation::Modulator&> (*macros[i]);
            const float position = macro.parameters()[0]->getCurrentExplicitValue() / 100.0f;
            REQUIRE (macro.getName().toStdString() == preset.macros[i].name);

            for (auto* p : te::getAllParametersBeingModifiedBy (session.project().edit(), macro))
            {
                const auto& targets = preset.macros[i].targets;
                const auto target = std::ranges::find_if (targets, [&] (auto& t) { return t.setting == dynamic_cast<devices::DeviceParameter&> (*p).info.id && t.device == nameOf (p->getOwnerID()); });
                REQUIRE (target != targets.end());
                const auto level = [&] (const std::string& text)
                {
                    const auto unit = commands::toUnit (dynamic_cast<devices::DeviceParameter&> (*p).info.unit);
                    return p->valueRange.convertTo0to1 ((float) *commands::parseNumber (text, unit));
                };

                ++numTargets;
                const float now = p->valueRange.convertTo0to1 (p->getCurrentExplicitValue());
                const float jump = std::abs (levelAt (*p, macro, position) - now);
                largestJump = std::max (largestJump, jump);

                // As a share of the way. Settings that move together from different places can't all go the whole way.
                const float from = level (target->from), way = level (target->to) - from;
                const float miss = std::max (std::abs (levelAt (*p, macro, 0) - from), std::abs (levelAt (*p, macro, 1) - from - way)) / std::abs (way);
                if (targets.size() == 1) CHECK (miss < 0.001f);
                if (miss > largestMiss) { largestMiss = miss; worst = preset.name + " " + target->setting; }
            }
        }

        REQUIRE (session.undo());
    }

    INFO (numTargets << " targets, largest jump " << largestJump << ", ends missed by up to " << largestMiss << " of the way in " << worst);
    CHECK (numTargets > 200);
    CHECK (largestJump < 1.0e-5f);
    CHECK (largestMiss < 0.15f);
}

TEST_CASE_METHOD (Fixture, "the time that the macros of presets take", "[.modulation-load]")
{
    constexpr int numTracks = 10;
    std::string script;
    for (int i = 0; i < numTracks; ++i)
        script += "t = track.add('T" + std::to_string (i) + "'); device.add(t, 'wavetable', preset='Air Pad'); clip.add(t, at=1, len=4bar, notes='C3@1:4 E3@1:4 G3@1:4 B3@1:4')\n";
    run (script);

    const auto secondsFor = [this]
    {
        setAudioThreads (*engine, 1);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        play (8.0);
        return (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
    };

    play (0.1);
    const double with = secondsFor();
    std::string all;
    for (auto* m : session.project().modulators()) all += (all.empty() ? "m" : ", m") + std::to_string (Project::numberOf (m->state));
    run ("mod.delete([" + all + "])");
    const double without = secondsFor();
    WARN ("eight seconds of " << numTracks << " pads took " << with << " s with their macros and " << without << " s without");
}
