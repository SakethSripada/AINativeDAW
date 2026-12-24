#include "Adding.h"
#include "ui/devices/DeviceActions.h"
#include "ui/library/Placing.h"

namespace daw::ui::adding
{
namespace
{
/** What a script called this, or 0. */
int madeAs (const commands::Session::Outcome& done, const char* name)
{
    const auto made = done.bindings.find (name);
    return made != done.bindings.end() ? made->second.number : 0;
}
}

void go (Workspace& w, const Destination& d)
{
    if (const auto* c = w.scene.clip (d.clip))
    {
        w.selection.selectClip (c->number, d.track != 0 ? d.track : c->owner, c->pattern);
        if (w.onReveal) w.onReveal ({ c->start, c->end() });
    }
    else if (d.track != 0) w.selectTrack (d.track);

    if (w.scene.device (d.device) != nullptr) w.selection.setDevice (d.device);
    if (! w.onOpenEditor) return;
    if (d.view == View::steps) w.onOpenEditor (Editor::steps);
    if (d.view == View::notes) w.onOpenEditor (Editor::notes);
    if (d.view == View::sound) w.onOpenEditor (Editor::devices);
}

bool run (Workspace& w, const juce::String& label, const juce::String& script, bool shouldStay)
{
    const auto done = w.run (label, script);
    if (! done) return false;

    Destination to;
    to.clip = madeAs (*done, "clip1");
    to.track = madeAs (*done, "track1");
    const int device = madeAs (*done, "device1");
    if (to.track == 0) to.track = to.clip != 0 && w.scene.clip (to.clip) != nullptr ? w.scene.clip (to.clip)->owner : w.scene.channelOf (device);

    const auto* added = w.scene.device (device);
    if (added != nullptr && ! added->isInstrument)
    {
        to.device = device;
        to.view = View::sound;
    }
    else if (to.clip != 0) to.view = View::notes;
    else if (madeAs (*done, "track1") != 0) to.view = placing::kindOf (w, to.track) == commands::TrackKind::drums ? View::steps : View::notes;

    if (shouldStay) to.view = View::song;
    if (to.track != 0) go (w, to);

    // A plugin is played from its own window.
    if (! shouldStay)
        for (auto& d : w.scene.devicesOn (to.track))
            if (d.type.empty() && (d.isInstrument ? added == nullptr || d.number == device : d.number == device)) { openDevice (w, d.number); break; }
    return true;
}
}
