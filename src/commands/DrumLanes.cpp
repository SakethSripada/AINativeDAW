#include "DrumLanes.h"
#include "devices/DevicePlugin.h"
#include "dsp/devices/kit/KitDevice.h"
#include "model/Patterns.h"

namespace daw::commands
{
std::vector<notation::Lane> kitLanes (int track)
{
    std::vector<notation::Lane> lanes;
    for (auto& pad : dsp::kit::pads) lanes.push_back ({ std::string (pad.id), track, pad.key, true });
    return lanes;
}

std::vector<notation::Lane> lanesFor (const Project& project, const juce::ValueTree& pattern)
{
    auto lanes = patterns::lanesOf (project, pattern);
    if (lanes.size() != 1) return lanes;

    for (auto* device : project.devicesOn ({ Kind::track, lanes.front().channel }))
    {
        if (! device->isSynth()) continue;
        const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (device);
        if (builtIn == nullptr || dynamic_cast<const dsp::KitDevice*> (builtIn->processor()) == nullptr) break;

        // The name of the track still works, and comes last so that notes are printed with their drums.
        auto drums = kitLanes (lanes.front().channel);
        drums.push_back (lanes.front());
        return drums;
    }

    return lanes;
}
}
