#include "SidechainChoice.h"

namespace daw::ui
{
void SidechainChoice::setWords (juce::String newLabel, juce::String whenNone)
{
    label = std::move (newLabel);
    if (std::exchange (wordForNone, whenNone) != whenNone) shownNames = { juce::String() };      // so that the menu is made anew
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
    std::vector<int> tracks;
    std::vector<juce::String> names;

    for (auto& t : device.workspace.scene.trackList())
        if (t.number != own)
        {
            tracks.push_back (t.number);
            names.push_back (t.name);
        }

    if (tracks != shownTracks || names != shownNames)
    {
        std::vector<Dropdown::Item> items { { none, wordForNone } };
        for (std::size_t i = 0; i < tracks.size(); ++i) items.push_back ({ tracks[i], names[i], device.workspace.scene.track (tracks[i])->color, i == 0 });
        dropdown.setItems (std::move (items));
        shownTracks = std::move (tracks);
        shownNames = std::move (names);
        shownSource = 0;
    }

    int source = none;
    if (const auto id = plugin->getSidechainSourceID(); id.isValid())
        if (const auto* track = te::findTrackForID (plugin->edit, id)) source = Project::numberOf (track->state);

    if (! listening.setting.empty() && device.choice (listening.setting) != listening.heard) source = none;

    if (std::exchange (shownSource, source) != source) dropdown.setSelected (source);
}
}
