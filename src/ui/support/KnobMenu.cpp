#include "KnobMenu.h"

namespace daw::ui
{
void addKnobTo (juce::PopupMenu& menu, Workspace& w, const AutomationKey& key)
{
    const auto& project = w.session.project();
    const commands::PropertyRef value { key.ref, key.property };
    const auto links = daw::controls::linksOf (project);
    const auto link = std::ranges::find_if (links, [&] (auto& l) { return l.target == key.ref && l.property == key.property; });

    const auto what = commands::generalNameOf (project, key.ref, key.property);
    const auto everywhere = daw::controls::generalLinks (project.edit().engine);
    const auto general = what ? std::ranges::find_if (everywhere, [&] (auto& l) { return l.what == *what; }) : everywhere.end();

    juce::PopupMenu knob;
    const auto learn = [&w, value] (bool isEverywhere)
    {
        w.knobs.learn (value, isEverywhere);
        if (w.onDone) w.onDone ("Move a knob or fader on your controller to connect it");
    };

    if (w.knobs.learning()) knob.addItem ("Stop waiting for a knob", [&w] { w.knobs.stopLearning(); });
    knob.addItem ("Connect in this song...", [learn] { learn (false); });
    knob.addItem ("Connect in all songs...", (bool) what, false, [learn] { learn (true); });
    if (link != links.end() || general != everywhere.end()) knob.addSeparator();
    if (link != links.end())          knob.addItem ("Disconnect " + toJuce (daw::controls::describe (link->knob)), [&w, value] { w.perform<commands::KnobDisconnect> ({ value, {} }, "Disconnect a knob"); });
    if (general != everywhere.end())  knob.addItem ("Disconnect " + toJuce (daw::controls::describe (general->knob)) + " in all songs", [&w, value] { w.perform<commands::KnobDisconnect> ({ value, true }, "Disconnect a knob"); });
    menu.addSubMenu ("MIDI knob", knob);
}
}
