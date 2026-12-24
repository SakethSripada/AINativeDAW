#include "SidechainChoice.h"

namespace daw::ui
{
void SidechainChoice::setWords (juce::String newLabel, juce::String whenNone)
{
    label = std::move (newLabel);
    wordForNone = std::move (whenNone);
    refresh();
    resized();
    repaint();
}

void SidechainChoice::refresh()
{
    const auto* plugin = device.plugin();
    if (plugin == nullptr) return;

    const int own = device.workspace.scene.channelOf (device.number);
    std::vector<Dropdown::Item> items { { none, wordForNone } };
    for (auto& t : device.workspace.scene.trackList())
        if (t.number != own) items.push_back ({ t.number, t.name, t.color, items.size() == 1, t.depth });
    dropdown.setItems (std::move (items));

    int source = none;
    if (const auto id = plugin->getSidechainSourceID(); id.isValid())
        if (const auto* track = te::findTrackForID (plugin->edit, id)) source = Project::numberOf (track->state);

    if (std::exchange (shownSource, source) != source) dropdown.setSelected (source);
}
}
