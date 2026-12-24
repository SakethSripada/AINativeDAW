#include "PatternActions.h"
#include "commands/PatternCommands.h"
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

juce::String usageText (const Workspace& workspace, int number)
{
    const auto* p = workspace.scene.pattern (number);
    if (p == nullptr) return {};
    if (number == newNumber) return "New, from bar " + juce::String (workspace.scene.bars().barAt (workspace.scene.clip (newNumber)->start));
    return p->uses == 0 ? "Not on the timeline yet" : p->uses == 1 ? juce::String() : "Used " + juce::String (p->uses) + " times";
}
}
