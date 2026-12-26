#include "Adding.h"
#include "ui/devices/DeviceActions.h"

namespace daw::ui::adding
{
bool run (Workspace& w, const juce::String& label, const juce::String& script, Then then)
{
    const auto done = w.run (label, script);
    if (! done) return false;
    w.openAdded (done->changes, then == Then::go);

    // A plugin is played from its own window.
    if (then != Then::stay)
        for (auto& c : done->changes)
            if (const auto* d = c.type == commands::Change::Type::added && c.object.kind == Kind::device ? w.scene.device (c.object.number) : nullptr; d != nullptr && ((d->type.empty() && d->hasWindow) || then == Then::openWindow))
            {
                openDevice (w, d->number);
                break;
            }

    return true;
}

bool run (Workspace& w, const Drop& drop)       { return run (w, drop.label, drop.script, drop.staysInView ? Then::openWindow : Then::go); }
}
