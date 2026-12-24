#include "Adding.h"
#include "ui/devices/DeviceActions.h"

namespace daw::ui::adding
{
bool run (Workspace& w, const juce::String& label, const juce::String& script, bool shouldStay)
{
    const auto done = w.run (label, script);
    if (! done) return false;

    if (shouldStay)
    {
        if (const auto track = done->bindings.find ("track1"); track != done->bindings.end()) w.selectTrack (track->second.number);
        return true;
    }

    w.openAdded (done->changes);

    // A plugin is played from its own window.
    for (auto& c : done->changes)
        if (c.type == commands::Change::Type::added && c.object.kind == Kind::device)
            if (const auto* d = w.scene.device (c.object.number); d != nullptr && d->type.empty()) { openDevice (w, d->number); break; }
    return true;
}
}
