#include "commands/SessionFixture.h"
#include "commands/PresetAudition.h"
#include "commands/Query.h"
#include "devices/Catalog.h"
#include "devices/DevicePlugin.h"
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
    REQUIRE (run ("preset.use(t1, 'Pure Sub')").empty());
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
    REQUIRE (run ("preset.use(t1, 'Clean 808')").empty());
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
    REQUIRE (run ("preset.use(t1, 'glass bell')").empty());
    CHECK (chain().starts_with ("wavetable"));

    CHECK (run ("preset.use(t1, 'No Such Sound')").find ("there is no preset") != std::string::npos);
    const auto all = presets::all();
    const auto effect = std::ranges::find_if (all, [] (auto& p) { return p.device == "reverb"; });
    REQUIRE (effect != all.end());
    CHECK (run ("preset.use(t1, '" + effect->name + "', device='reverb')").find ("device.add(t1, 'reverb'") != std::string::npos);
}

TEST_CASE ("every preset that sounds without a pack is heard soon", "[commands][presets][audition]")
{
    // One of each device: what takes time is making the device, not the settings.
    std::set<std::string> done;
    for (auto& p : presets::all())
    {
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
