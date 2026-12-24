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

void SidechainChoice::choose (int track)
{
    const auto source = track == none ? std::string ("none") : trackRef (track).toString();
    if (listening.setting.empty()) return device.setProperty ("sidechain", toJuce (source));

    const auto& choices = device.info (device.indexOf (listening.setting)).choices;
    device.begin ("Sidechain");
    if (! device.isChanging()) return;
    device.changeProperties ({ { device.ref, "sidechain", source }, { device.ref, listening.setting, std::string (choices[(std::size_t) (track == none ? listening.own : listening.heard)]) } });
    device.end (true);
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

    if (! listening.setting.empty() && device.choice (listening.setting) != listening.heard) source = none;

    if (std::exchange (shownSource, source) != source) dropdown.setSelected (source);
}
}
