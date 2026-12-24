#include "LoudnessTarget.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
namespace
{
/** Settings that a whole mix can take without being noticed much. How loud it gets is left to matchLoudness. */
struct Stage { const char* type; const char* settings; };
constexpr std::array<Stage, 4> stages
{{
    { "eq",         "b1.on=on; b1.type='Low cut'; b1.freq=25Hz; b3.on=on; b3.type='High shelf'; b3.freq=9kHz; b3.gain=1dB" },
    { "compressor", "style=Glue; threshold=-18dB; ratio=2:1; attack=30ms; autoRelease=on; sidechainLowCut=100Hz" },
    { "tape",       "speed='15 ips'; drive=3dB; wow=0%; flutter=0%" },
    { "limiter",    "lookahead=3ms" }
}};

/** The last of a type on the master, or 0. */
int onMaster (const Scene& scene, std::string_view type)
{
    int found = 0;
    for (auto& d : scene.devicesOn (masterChannel)) if (d.type == type) found = d.number;
    return found;
}

juce::String decibels (double v)        { return juce::String (v, 1) + "dB"; }
}

juce::String masteringScript (const Scene& scene, const LoudnessTarget& target)
{
    juce::String script, before;

    for (auto& stage : stages)
    {
        if (const int there = onMaster (scene, stage.type); there != 0)
        {
            before = toJuce (deviceRef (there).toString());
            continue;
        }

        const juce::String name (stage.type), quoted = "'" + name + "'";
        script << name << " = device.add(master, " << quoted << "" << (before.isEmpty() ? juce::String() : ", after=" + before) << ")\n";
        if (before.isEmpty() && ! scene.devicesOn (masterChannel).empty()) script << "device.move(" << name << ", on=master)\n";
        script << "device.set(" << name << ", \"" << stage.settings << "\")\n";
        if (name == "limiter") script << "limiter.ceiling = " << decibels (target.truePeak) << "\n";
        before = name;
    }

    return script;
}

void addMasteringChain (Workspace& w, const LoudnessTarget& target)
{
    if (const auto script = masteringScript (w.scene, target); script.isNotEmpty()) w.run ("Add mastering chain", script);
}

void matchLoudness (Workspace& w, const LoudnessTarget& target, const Transport::Loudness& measured)
{
    const int limiter = onMaster (w.scene, "limiter");
    if (limiter == 0 || ! isMeasured (measured)) return;

    // What the limiter can't take back is left to the fader, which comes after it.
    const ShownDevice device (w, limiter);
    const double missing = target.loudness - measured.integrated, fader = w.scene.masterVolume();
    const double wanted = device.value ("gain") + fader + missing, gain = juce::jlimit (0.0, 30.0, wanted);
    const auto ref = toJuce (deviceRef (limiter).toString());
    w.run ("Match " + juce::String (target.name).toLowerCase() + " loudness",
           ref + ".gain = " + decibels (gain) + "\n" + ref + ".ceiling = " + decibels (target.truePeak) + "\nmaster.vol = " + decibels (juce::jlimit (-100.0, 0.0, wanted - gain)));
    w.transport.restartLoudness();
}
}
