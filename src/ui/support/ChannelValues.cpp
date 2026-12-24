#include "ChannelValues.h"

namespace daw::ui
{
ChannelValues ChannelValues::now (const Workspace& w, int channel)
{
    const auto* t = w.scene.track (channel);
    ChannelValues v { t != nullptr ? t->volume : w.scene.masterVolume(), t != nullptr ? (double) t->pan : 0.0 };
    if (! w.scene.isAutomated (channel)) return v;

    const auto ref = channelRef (channel);
    const auto* level = w.scene.curve ({ ref, "vol" });
    const auto* pan = w.scene.curve ({ ref, "pan" });
    const auto* fader = level != nullptr || pan != nullptr ? w.session.project().volumeOf (ref) : nullptr;
    if (fader == nullptr) return v;

    // From the curves, because the engine only follows them while it plays.
    const auto at = w.transport.position();
    const auto valueOf = [at] (const te::AutomatableParameter& p, const AutomationItem& curve) { return p.valueRange.convertFrom0to1 (levelAt (curve.points, at)); };
    v.hasLevelCurve = level != nullptr;
    v.hasPanCurve = pan != nullptr;
    if (level != nullptr) v.volume = te::volumeFaderPositionToDB (valueOf (*fader->volParam, *level));
    if (pan != nullptr)   v.pan = 100.0 * valueOf (*fader->panParam, *pan);
    return v;
}
}
