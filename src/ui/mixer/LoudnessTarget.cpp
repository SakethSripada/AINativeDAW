#include "LoudnessTarget.h"
#include "devices/DevicePlugin.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
namespace
{
/** Settings that a whole mix can take without being noticed much. How loud it gets is left to matchLoudness. */
struct Stage { const char* type; const char* settings; };
constexpr std::array<Stage, 4> stages
{{
    { "eq",         "b1.on=on; b1.type='Low cut'; b1.freq=25Hz; b2.on=on; b2.type='High shelf'; b2.freq=9kHz; b2.gain=1dB" },
    { "compressor", "style=Glue; threshold=-18dB; ratio=2:1; attack=30ms; autoRelease=on; sidechainLowCut=100Hz" },
    { "tape",       "speed='15 ips'; drive=3dB; wow=0%; flutter=0%" },
    { "limiter",    "lookahead=3ms" }
}};

/** The place of the last of a type on the master, or -1. */
int placeOf (const std::vector<DeviceItem>& chain, std::string_view type)
{
    int found = -1;
    for (int i = 0; i < (int) chain.size(); ++i) if (chain[(std::size_t) i].type == type) found = i;
    return found;
}

juce::String decibels (double v)        { return juce::String (v, 1) + "dB"; }
}

juce::String masteringScript (const Scene& scene, const LoudnessTarget& target)
{
    // Whatever is behind a limiter could go over its ceiling, so what is missing comes before it.
    const auto& chain = scene.devicesOn (masterChannel);
    const int limiter = placeOf (chain, "limiter");
    juce::String script, before;

    for (auto& stage : stages)
    {
        if (const int there = placeOf (chain, stage.type); there >= 0)
        {
            if (limiter < 0 || there < limiter) before = toJuce (deviceRef (chain[(std::size_t) there].number).toString());
            continue;
        }

        const juce::String name (stage.type);
        const bool isLimiter = name == "limiter";
        script << name << " = device.add(master, '" << name << "')\n";
        if (! isLimiter && ! (before.isEmpty() && chain.empty())) script << "device.move(" << name << (before.isEmpty() ? juce::String (", on=master") : ", after=" + before) << ")\n";
        script << "device.set(" << name << ", \"" << stage.settings << "\")\n";
        if (isLimiter) script << "limiter.ceiling = " << decibels (target.truePeak) << "\n";
        before = name;
    }

    return script;
}

void addMasteringChain (Workspace& w, const LoudnessTarget& target)
{
    if (const auto script = masteringScript (w.scene, target); script.isNotEmpty()) w.run ("Add mastering chain", script);
}

void matchLoudness (Workspace& w, const LoudnessTarget& target, float measured)
{
    const auto& chain = w.scene.devicesOn (masterChannel);
    const int place = placeOf (chain, "limiter");
    if (place < 0) return;

    // What the limiter can't take back is left to the fader, which comes after it. One with a curve goes its own way.
    const auto& limiter = chain[(std::size_t) place];
    const bool isFaderFree = w.scene.curve ({ channelRef (masterChannel), "vol" }) == nullptr;
    const double missing = target.loudness - measured, before = limiter.isActive ? ShownDevice (w, limiter.number).value ("gain") : 0.0;
    const double wanted = before + missing + (isFaderFree ? w.scene.masterVolume() : 0.0), gain = juce::jlimit (0.0, 30.0, wanted);
    const auto ref = toJuce (deviceRef (limiter.number).toString());
    juce::String script = ref + ".gain = " + decibels (gain) + "\n" + ref + ".ceiling = " + decibels (target.truePeak);
    if (! limiter.isActive) script << "\n" << ref << ".active = on";
    if (isFaderFree) script << "\nmaster.vol = " << decibels (juce::jlimit (-100.0, 0.0, wanted - gain));
    if (! w.run ("Match " + juce::String (target.name).toLowerCase() + " loudness", script) || ! w.onDone) return;
    w.onDone ("The song was at " + decibelText (measured) + " LUFS and is " + (std::abs (missing) < 0.05 ? juce::String ("as loud as it was") : juce::String (std::abs (missing), 1) + " dB " + (missing > 0 ? "louder" : "quieter")) + " now");
}

std::vector<double> masterSettings (const Workspace& w)
{
    std::vector<double> settings { w.scene.masterVolume() };
    for (auto& d : w.scene.devicesOn (masterChannel))
    {
        settings.push_back (d.isActive ? d.number : -d.number);
        if (d.type != "limiter") continue;
        const auto* device = dynamic_cast<const devices::DevicePlugin*> (w.session.project().device (d.number));
        if (const auto* gain = device != nullptr ? device->parameter ("gain") : nullptr) settings.push_back (gain->getCurrentExplicitValue());
    }
    return settings;
}
}
