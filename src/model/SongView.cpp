#include "SongView.h"

namespace daw::songview
{
namespace
{
juce::ValueTree header (const Project& p)       { return p.edit().state.getChildWithName (ids::project); }
}

Settings read (const Project& project)
{
    const auto tree = header (project);
    Settings s;
    s.grid = std::max<notation::Ticks> (-1, (juce::int64) tree.getProperty (ids::songGrid, (juce::int64) s.grid));
    s.cutsBelow = tree.getProperty (ids::cutsBelow, s.cutsBelow);
    s.movesAutomation = tree.getProperty (ids::movesAutomation, s.movesAutomation);

    // "3=1 8=0": folded, and unfolded although it would fold by itself.
    for (auto& entry : juce::StringArray::fromTokens (tree[ids::foldedGroups].toString(), false))
        if (const int group = entry.upToFirstOccurrenceOf ("=", false, false).getIntValue(); group > 0)
            s.folded[group] = entry.endsWith ("=1");

    return s;
}

void write (const Project& project, const Settings& s)
{
    juce::StringArray groups;
    for (auto& [group, isFolded] : s.folded)
        if (const auto* track = project.track (group); track != nullptr && Project::isGroup (*track))
            groups.add (juce::String (group) + (isFolded ? "=1" : "=0"));

    auto tree = header (project);
    tree.setProperty (ids::songGrid, (juce::int64) s.grid, nullptr);
    tree.setProperty (ids::cutsBelow, s.cutsBelow, nullptr);
    tree.setProperty (ids::movesAutomation, s.movesAutomation, nullptr);
    tree.setProperty (ids::foldedGroups, groups.joinIntoString (" "), nullptr);
}
}
