#pragma once

#include "ui/arrangement/ArrangementLayout.h"

namespace daw::ui
{
/** The engine's side of the lanes that are shown: how each value is written and where it is
    now. Found once after each change of the project, because lanes are drawn on every frame. */
class LaneValues
{
public:
    void update (const Project& project, const std::vector<ArrangementLayout::Lane>& lanes)
    {
        list.clear();
        for (auto& lane : lanes) list.push_back ({ lane.key, automationName (project, lane.key), AutomatedValue::find (project, lane.key) });
    }

    const AutomatedValue* find (const AutomationKey& key) const
    {
        const auto* entry = entryOf (key);
        return entry != nullptr && entry->value ? &*entry->value : nullptr;
    }

    juce::String nameOf (const AutomationKey& key) const
    {
        const auto* entry = entryOf (key);
        return entry != nullptr ? entry->name : juce::String();
    }

private:
    struct Entry { AutomationKey key; juce::String name; std::optional<AutomatedValue> value; };
    std::vector<Entry> list;

    const Entry* entryOf (const AutomationKey& key) const
    {
        const auto found = std::find_if (list.begin(), list.end(), [&] (auto& e) { return e.key == key; });
        return found != list.end() ? &*found : nullptr;
    }
};
}
