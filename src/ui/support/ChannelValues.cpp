#include "ChannelValues.h"

namespace daw::ui
{
ChannelValues ChannelValues::now (const Workspace& w, int channel)
{
    const auto* t = w.scene.track (channel);
    ChannelValues v { t != nullptr ? t->volume : w.scene.masterVolume(), t != nullptr ? (double) t->pan : 0.0 };
    if (! w.scene.isAutomated (channel)) return v;

    const auto ref = channelRef (channel);
    v.hasLevelCurve = w.scene.curve ({ ref, "vol" }) != nullptr;
    v.hasPanCurve = w.scene.curve ({ ref, "pan" }) != nullptr;
    const auto* fader = v.hasLevelCurve || v.hasPanCurve ? w.session.project().volumeOf (ref) : nullptr;
    if (fader == nullptr) return v;
    if (v.hasLevelCurve) v.volume = te::volumeFaderPositionToDB (fader->volParam->getCurrentBaseValue());
    if (v.hasPanCurve)   v.pan = 100.0 * fader->panParam->getCurrentBaseValue();
    return v;
}
}
