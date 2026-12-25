#include "PatternActions.h"
#include "commands/PatternCommands.h"
#include "commands/ReadyPatternCommands.h"
#include "commands/TrackSound.h"
#include "library/ReadyPatterns.h"
#include "ui/support/Prompt.h"
#include <map>

namespace daw::ui
{
bool PatternActions::canPerform (Action a) const
{
    switch (a)
    {
        case Action::newPattern:        return workspace.selection.track() > 0;
        case Action::duplicatePattern:
        case Action::renamePattern:
        case Action::deletePattern:     return workspace.target().pattern > 0;
        default:                        return false;
    }
}

void PatternActions::perform (Action a, juce::Component& owner)
{
    if (a == Action::newPattern) return workspace.addClip();
    const auto* p = workspace.scene.pattern (workspace.target().pattern);
    if (p == nullptr || p->number == newNumber) return;
    const int number = p->number;

    if (a == Action::duplicatePattern)
    {
        duplicate (*p);
    }
    else if (a == Action::renamePattern)
    {
        askForText (owner, "Rename pattern", p->name, [this, number] (juce::String name) { workspace.setProperty ({ Kind::pattern, number }, "name", name); });
    }
    else if (a == Action::deletePattern)
    {
        workspace.perform<commands::PatternDelete> ({ { PatternRef { number } } });
    }
}

/** The copy becomes a clip of its own behind the one that is shown, so that it can be heard. */
void PatternActions::duplicate (const PatternItem& p)
{
    const auto* shown = workspace.scene.clip (workspace.target().clip);
    const auto length = shown != nullptr ? shown->length : p.length;
    auto at = shown != nullptr ? shown->end() : 0;
    for (auto& c : workspace.scene.clipList()) if (c.owner == p.owner && c.start < at + length && c.end() > at) at = c.end();

    juce::String script;
    script << "copy = pattern.copy(" << toJuce (Ref { Kind::pattern, p.number }.toString()) << ")\n"
           << "clip = clip.place(copy, at=" << toJuce (notation::printPosition (workspace.scene.bars().toPosition (at))) << ", len=" << toJuce (notation::printTicks (length)) << ")";
    const auto done = workspace.run ("Duplicate pattern", script);
    if (! done) return;
    workspace.open ({ .track = workspace.selection.track(), .clip = done->bindings.at ("clip").number });
}

juce::PopupMenu PatternActions::readyMenu (Ticks at)
{
    juce::PopupMenu menu;

    for (auto [kind, title] : { std::pair { "drums", "Beats" }, std::pair { "bass", "Bass lines" }, std::pair { "chords", "Chords" }, std::pair { "melody", "Melodies" } })
    {
        juce::PopupMenu names;
        // What fits the bars of the song first, and the rest under its own time signature.
        const auto meter = workspace.scene.bars().at (at).meter;
        std::map<std::string, juce::PopupMenu> others;
        for (auto* p : library::findReadyPatterns ({}, kind))
            (p->meter == meter ? names : others[p->meter.toString()]).addItem (toJuce (p->name), [this, name = p->name, at] { useReady (name, at); });
        if (! others.empty() && names.getNumItems() > 0) names.addSeparator();
        for (auto& [title, list] : others) names.addSubMenu ("In " + toJuce (title), list);
        menu.addSubMenu (title, names);
    }

    return menu;
}

void PatternActions::useReady (const std::string& name, Ticks at)
{
    const auto pattern = library::readyPattern (name);
    if (! pattern) return;
    const bool isBeat = (*pattern)->kind == "drums";
    const auto& project = workspace.session.project();
    std::optional<TrackRef> on;

    if (const auto* track = project.track (workspace.selection.track()))
    {
        const auto kind = commands::kindOf (project, *track);
        if (kind == commands::TrackKind::empty || kind == (isBeat ? commands::TrackKind::drums : commands::TrackKind::melodic)) on = TrackRef { workspace.selection.track() };
    }

    const auto clip = workspace.perform<commands::PatternUse> ({ name, notation::Position { workspace.scene.bars().toPosition (at).bar }, {}, on }, "Use " + toJuce (name));
    if (const auto* item = clip ? workspace.scene.clip (clip->number) : nullptr) workspace.open ({ .track = item->owner, .clip = clip->number });
}

juce::String usageText (const Workspace& workspace, int number)
{
    const auto* p = workspace.scene.pattern (number);
    if (p == nullptr) return {};
    if (number == newNumber) return "New, from bar " + juce::String (workspace.scene.bars().barAt (workspace.scene.clip (newNumber)->start));
    return p->uses == 0 ? "Not on the timeline yet" : p->uses == 1 ? juce::String() : "Used " + juce::String (p->uses) + " times";
}
}
