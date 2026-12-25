#include "commands/SessionFixture.h"
#include "commands/PresetAudition.h"
#include "commands/PresetCommands.h"
#include "commands/Query.h"
#include "devices/Catalog.h"
#include "devices/DevicePlugin.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"
#include "modulation/Modulator.h"
#include <chrono>

using namespace daw;
using namespace daw::commands;

namespace
{
struct UseFixture : test::SessionFixture
{
    std::string run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        return outcome ? std::string() : outcome.error().message;
    }

    std::string chain()
    {
        std::string text;
        for (auto* d : session.project().devicesOn ({ Kind::track, 1 }))
            text += (text.empty() ? "" : " ") + std::string (dynamic_cast<const devices::DevicePlugin*> (d)->type()->id) + std::to_string (Project::numberOf (d->state));
        return text;
    }

    std::string about (const std::string& ref)
    {
        const auto text = read (session, ref);
        return text ? *text : text.error().message;
    }
};
}

TEST_CASE_METHOD (UseFixture, "using a preset of the same instrument keeps the device", "[commands][presets]")
{
    REQUIRE (run ("a = track.add('A'); device.add(a, 'wavetable')").empty());
    REQUIRE (run ("sound.use('Pure Sub', on=t1)").empty());
    CHECK (chain().starts_with ("wavetable1"));
    CHECK (about ("d1").find ("preset=\"Pure Sub\"") != std::string::npos);
    REQUIRE (session.undo());
    CHECK (about ("d1").find ("preset=") == std::string::npos);
}

TEST_CASE_METHOD (UseFixture, "using a preset of another instrument takes away what the old one brought and nothing else", "[commands][presets]")
{
    REQUIRE (run ("a = track.add('A'); device.add(a, 'wavetable', preset='Talking Growl')").empty());
    const auto brought = chain();
    REQUIRE (brought.find ("saturator") != std::string::npos);
    REQUIRE (run ("e = device.add(t1, 'gate')").empty());

    const auto before = state();
    REQUIRE (run ("sound.use('Clean 808', on=t1)").empty());
    const auto now = chain();
    CHECK (now.starts_with ("bass808"));
    CHECK (now.find ("gate") != std::string::npos);
    CHECK (now.find ("saturator") == std::string::npos);
    CHECK (now.find ("wavetable") == std::string::npos);

    // The macros of the first went with it: only those of the second are left.
    const auto macros = about ("t1");
    CHECK (macros.find ("Movement") == std::string::npos);

    REQUIRE (session.undo());
    CHECK (chain().starts_with (brought));
    CHECK (state() == before);
}

TEST_CASE_METHOD (UseFixture, "a track without an instrument gets one, and effects are turned away", "[commands][presets]")
{
    REQUIRE (run ("track.add('A')").empty());
    REQUIRE (run ("sound.use('glass bell', on=t1)").empty());
    CHECK (chain().starts_with ("wavetable"));

    CHECK (run ("sound.use('No Such Sound', on=t1)").find ("there is no sound") != std::string::npos);
    const auto all = presets::all();
    const auto effect = std::ranges::find_if (all, [] (auto& p) { return p.device == "reverb"; });
    REQUIRE (effect != all.end());
    CHECK (run ("sound.use('reverb/" + effect->name + "', on=t1)").find ("device.add(t1, 'reverb'") != std::string::npos);
}

TEST_CASE_METHOD (UseFixture, "a sound that starts with note effects is used and replaced as a whole", "[commands][presets][noteeffect]")
{
    REQUIRE (run ("a = track.add('A'); device.add(a, 'humanize'); device.add(a, 'wavetable', preset='Pure Sub'); device.add(a, 'gate')").empty());
    const auto before = chain();
    REQUIRE (run ("i = sound.use('Neon Runner', on=t1); i.level = -3dB").empty());
    CHECK (chain() == "humanize1 arp5 wavetable6 delay7 gate4");
    for (auto* ref : { "d5", "d6" }) CHECK (about (ref).find ("preset=\"Neon Runner\"") != std::string::npos);
    CHECK (devicesOfPreset (session.project(), { 7 }).size() == 3);
    CHECK (devicesOfPreset (session.project(), { 7 }).front().number == 5);
    CHECK (devicesOfPreset (session.project(), { 4 }).size() == 1);

    // Another pattern leaves the instrument, its effect and the macros where they are.
    REQUIRE (run ("preset.load(d5, 'Gallop')").empty());
    CHECK (chain() == "humanize1 arp5 wavetable6 delay7 gate4");
    CHECK (about ("d5").find ("preset=\"Gallop\"") != std::string::npos);
    CHECK (about ("d6").find ("preset=\"Neon Runner\"") != std::string::npos);
    CHECK (about ("modulators").find ("Movement") != std::string::npos);

    REQUIRE (run ("sound.use('Pure Sub', on=t1)").empty());
    CHECK (chain().starts_with ("humanize1 wavetable"));
    CHECK (chain().find ("arp") == std::string::npos);
    CHECK (chain().find ("delay") == std::string::npos);
    CHECK (chain().ends_with ("gate4"));
    for (int i = 0; i < 3; ++i) REQUIRE (session.undo());
    CHECK (chain() == before);

    CHECK (run ("sound.use('Gallop', on=t1)").find ("device.add(t1, 'arp'") != std::string::npos);
}

TEST_CASE ("a preset is heard with what it is for", "[commands][presets][audition]")
{
    const auto heard = [] (const char* name)
    {
        const auto& all = presets::all();
        const auto found = std::ranges::find (all, name, &presets::Preset::name);
        REQUIRE (found != all.end());
        StereoAudio audio;
        REQUIRE (auditionPreset (*found, [&] (auto left, auto right)
        {
            audio.left.insert (audio.left.end(), left.begin(), left.end());
            audio.right.insert (audio.right.end(), right.begin(), right.end());
            return true;
        }));
        CHECK (audio.left.size() == (std::size_t) (auditionSeconds (*found) * PresetSound::sampleRate));
        return std::pair (*found, audio);
    };

    // Note effects play their notes, also in front of an instrument.
    for (auto* name : { "Gallop", "Neon Runner" })
    {
        const auto [preset, audio] = heard (name);
        CHECK (audio.left == PresetSound::create (preset)->play (phraseFor (preset)).left);
    }

    // One voice and nothing else goes through what is for voices: its pitch is clear nearly all the time that it sings.
    const auto shareWithPitch = [] (const StereoAudio& audio)
    {
        dsp::VoicePitchTracker tracker;
        tracker.prepare (PresetSound::sampleRate, { 65, 1200 });
        int count = 0, voiced = 0;
        for (float x : audio.left) if (tracker.push (x)) { ++count; voiced += tracker.reading().isVoiced ? 1 : 0; }
        return (double) voiced / count;
    };
    const auto& all = presets::all();
    const auto tune = std::ranges::find (all, "tune", &presets::Preset::device);
    REQUIRE (tune != all.end());
    CHECK (shareWithPitch (heard (tune->name.c_str()).second) > 0.5);
    CHECK (shareWithPitch (heard ("Hear Yourself").second) > 0.5);
}

TEST_CASE ("every preset that sounds without a pack is heard soon", "[commands][presets][audition]")
{
    // One of each device: what takes time is making the device, not the settings.
    std::set<std::string> done;
    for (auto& p : presets::all())
    {
        if (! p.isFactory) continue;                    // saved by another test, with a sample that is gone by now
        if (p.device == "instrument" || ! done.insert (p.device).second) continue;
        INFO (p.device << ": " << p.name);
        const auto start = std::chrono::steady_clock::now();
        double untilHeard = 0;
        std::size_t made = 0;
        float peak = 0;

        const auto status = auditionPreset (p, [&] (auto left, auto)
        {
            made += left.size();
            for (float x : left) peak = std::max (peak, std::abs (x));
            if (untilHeard == 0 && made >= 2400) untilHeard = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
            return made < 48000;
        });

        REQUIRE (status);
        CHECK (peak > 0.001f);
        CHECK (peak < 4.0f);
        CHECK (made < 50000);                           // it stopped when it was told to
        UNSCOPED_INFO ("heard after " << untilHeard * 1000 << " ms");
        CHECK (untilHeard < 1.0);                       // generous, because test machines are busy
    }

    CHECK (done.size() > 15);
}

TEST_CASE_METHOD (UseFixture, "using a preset leaves instruments that were added to play along", "[commands][presets]")
{
    REQUIRE (run ("a = track.add('A'); device.add(a, 'wavetable'); device.add(a, 'drum'); device.add(a, 'eq')").empty());
    const auto done = session.run ("sound.use('Clean 808', on=t1)", {});
    REQUIRE (done);
    CHECK (chain().starts_with ("bass8084 "));           // in the place of the first
    CHECK (chain().ends_with ("drum2 eq3"));
    CHECK (std::ranges::any_of (done->notices, [] (auto& n) { return n.find ("d2") != std::string::npos; }));

    REQUIRE (run ("sound.use('Glass Bell', on=t1, instead=d2)").empty());
    CHECK (chain().starts_with ("bass8084 "));
    CHECK (chain().find ("wavetable") != std::string::npos);
    CHECK (chain().find ("drum") == std::string::npos);
    CHECK (run ("sound.use('Glass Bell', on=t1, instead=d3)").find ("not an instrument") != std::string::npos);
}

TEST_CASE_METHOD (UseFixture, "a preset of a recorded instrument doesn't say that its sound is still to be set", "[commands][presets][sampled]")
{
    const auto all = presets::all();
    const auto found = std::ranges::find_if (all, [] (auto& p) { return p.device == "instrument" && presets::missingSound (p).empty(); });
    if (found == all.end()) SKIP ("no sound pack is installed");
    REQUIRE (run ("track.add('A')").empty());
    const auto done = session.run ("sound.use('instrument/" + found->name + "', on=t1)", {});
    REQUIRE (done);
    CHECK (std::ranges::none_of (done->notices, [] (auto& n) { return n.find ("silent") != std::string::npos; }));
}
