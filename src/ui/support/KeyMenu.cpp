#include "KeyMenu.h"
#include "model/MusicalKey.h"

namespace daw::ui
{
void addOtherScales (juce::PopupMenu& menu, Workspace& w)
{
    const auto now = MusicalKey::parse (w.scene.key());
    juce::PopupMenu scales;

    for (auto& scale : dsp::musicalScales())
    {
        if (scale.id == "major" || scale.id == "minor") continue;
        MusicalKey key { now ? now->root : 0, scale.contains (3, 0) && ! scale.contains (4, 0), &scale };
        scales.addItem (key.name(), true, now && now->otherScale == &scale, [&w, text = key.toText()] { w.setProperty ({ Kind::song, 0 }, "key", text); });
    }

    menu.addSubMenu ("Other scales", scales, true, nullptr, now && now->otherScale != nullptr);
}
}
