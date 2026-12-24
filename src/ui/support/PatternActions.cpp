#include "PatternActions.h"
#include "commands/PatternCommands.h"
#include "commands/ReadyPatternCommands.h"
#include "commands/TrackSound.h"
#include "library/ReadyPatterns.h"
#include "ui/support/Prompt.h"

namespace daw::ui
{
bool PatternActions::canPerform (Action a) const
{
    switch (a)
    {
        case Action::newPattern:        return workspace.selection.track() > 0;
        case Action::duplicatePattern:
        case Action::renamePattern:
        case Action::deletePattern:     return workspace.selection.pattern() != 0;
        default:                        return false;
    }
}

void PatternActions::select (int pattern)
{
    workspace.selection.clear();
    workspace.selection.setPattern (pattern);
}

void PatternActions::add()
{
    // Next to a group's pattern belongs another pattern of the group, not one of a single row.
    const auto* current = workspace.scene.pattern (workspace.selection.pattern());
    const int owner = current != nullptr ? current->owner : workspace.selection.track();
    if (const auto added = workspace.perform<commands::PatternAdd> ({ TrackRef { owner }, commands::Beats { workspace.scene.bar() }, {}, {} })) select (added->number);
}

void PatternActions::perform (Action a, juce::Component& owner)
{
    const int number = workspace.selection.pattern();
    const auto* p = workspace.scene.pattern (number);
    if (a == Action::newPattern) return add();
    if (p == nullptr) return;

    if (a == Action::duplicatePattern)
    {
        if (const auto copy = workspace.perform<commands::PatternCopy> ({ PatternRef { number }, {} })) select (copy->number);
    }
    else if (a == Action::renamePattern)
    {
        askForText (owner, "Rename pattern", p->name, [this, number] (juce::String name) { workspace.setProperty ({ Kind::pattern, number }, "name", name); });
    }
    else if (a == Action::deletePattern)
    {
        const int track = workspace.selection.track();
        if (workspace.perform<commands::PatternDelete> ({ { PatternRef { number } } })) workspace.selectTrack (track);
    }
}

juce::PopupMenu PatternActions::readyMenu (Ticks at)
{
    juce::PopupMenu menu;

    for (auto [kind, title] : { std::pair { "drums", "Beats" }, std::pair { "bass", "Bass lines" }, std::pair { "chords", "Chords" }, std::pair { "melody", "Melodies" } })
    {
        juce::PopupMenu names;
        for (auto* p : library::findReadyPatterns ({}, kind)) names.addItem (toJuce (p->name), [this, name = p->name, at] { useReady (name, at); });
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
    if (const auto* item = clip ? workspace.scene.clip (clip->number) : nullptr) select (item->pattern);
}

juce::String usageText (const Workspace& workspace, int number)
{
    const auto* p = workspace.scene.pattern (number);
    if (p == nullptr) return {};
    return p->uses == 0 ? "Not on the timeline yet" : p->uses == 1 ? "Used once" : "Used " + juce::String (p->uses) + " times";
}
}
