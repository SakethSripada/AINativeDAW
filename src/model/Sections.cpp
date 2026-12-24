#include "Sections.h"
#include "Clips.h"

namespace daw::sections
{
namespace
{
juce::ValueTree list (const Project& project)       { return project.edit().state.getChildWithName (ids::sections); }

juce::ValueTree nodeOf (const Project& project, int number)
{
    for (auto node : list (project))
        if (Project::numberOf (node) == number)
            return node;

    return {};
}

Status checkFree (const Project& project, Ticks start)
{
    for (auto& section : all (project))
        if (section.start == start)
            return Error { "'" + section.name + "' already starts at " + notation::printPosition (project.toPosition (start)) };

    return Ok {};
}

juce::String toString (const std::string& text)     { return juce::String (juce::CharPointer_UTF8 (text.c_str())); }
}

Ticks endOfSong (const Project& project)
{
    Ticks end = 0;
    for (auto& clip : clips::all (project)) end = std::max (end, clip.end());
    return end;
}

std::vector<Section> all (const Project& project, std::optional<Ticks> songEnd)
{
    std::vector<Section> result;

    for (const auto& node : list (project))
        result.push_back ({ Project::numberOf (node), node[ids::name].toString().toStdString(), (Ticks) (juce::int64) node[ids::start], 0, node[ids::color].toString().toStdString() });

    std::sort (result.begin(), result.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    if (result.empty()) return result;

    for (std::size_t i = 0; i + 1 < result.size(); ++i) result[i].end = result[i + 1].start;

    // A section without anything in it yet is still a bar long.
    const auto bars = project.bars();
    const auto bar = project.ticksPerBar();
    auto& last = result.back();
    last.end = std::max (bars.snapUp (songEnd ? *songEnd : endOfSong (project), bar), bars.next (bars.snapDown (last.start, bar), bar));
    return result;
}

std::optional<Section> find (const Project& project, int number)
{
    for (auto& section : all (project))
        if (section.number == number)
            return section;

    return {};
}

Result<Ref> add (Project& project, const std::string& name, Ticks start)
{
    if (auto status = checkFree (project, start); ! status) return status.error();
    juce::ValueTree node { ids::section, { { ids::name, toString (name) }, { ids::start, (juce::int64) start } } };
    const auto ref = project.assignRef (node, Kind::section);
    list (project).appendChild (node, &project.undo());
    return ref;
}

void setName (Project& project, int number, const std::string& name)
{
    nodeOf (project, number).setProperty (ids::name, toString (name), &project.undo());
}

void setColor (Project& project, int number, const std::string& color)
{
    auto node = nodeOf (project, number);
    if (color.empty()) node.removeProperty (ids::color, &project.undo());
    else               node.setProperty (ids::color, toString (color), &project.undo());
}

Status setStart (Project& project, int number, Ticks start)
{
    auto node = nodeOf (project, number);
    if ((Ticks) (juce::int64) node[ids::start] == start) return Ok {};
    if (auto status = checkFree (project, start); ! status) return status;
    node.setProperty (ids::start, (juce::int64) start, &project.undo());
    return Ok {};
}

void remove (Project& project, int number)
{
    list (project).removeChild (nodeOf (project, number), &project.undo());
}
}
