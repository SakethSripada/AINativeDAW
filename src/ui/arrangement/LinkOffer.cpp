#include "LinkOffer.h"
#include "commands/ClipCommands.h"
#include "commands/NoteCommands.h"
#include "commands/Properties.h"

namespace daw::ui
{
LinkOffer::LinkOffer (Workspace& w) : workspace (w)
{
    setTitle ("Linked clips changed");
    addAndMakeVisible (only);
    addAndMakeVisible (close);
    only.onClick = [this] { accept(); };
    close.onClick = [this] { dismiss(); };
    workspace.addListener (this);
    workspace.selection.addListener (this);
    remember();
}

LinkOffer::~LinkOffer()
{
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

void LinkOffer::remember()
{
    const auto* p = workspace.scene.pattern (workspace.selection.pattern());
    known = p != nullptr ? Known { p->number, p->edition, p->length, p->notes } : Known {};
}

void LinkOffer::selectionChanged()
{
    if (offered != 0 && workspace.target().clip != offered) dismiss();
    if (workspace.selection.pattern() != known.pattern) remember();
}

void LinkOffer::sceneChanged (int parts)
{
    if ((parts & (Scene::patterns | Scene::clips)) == 0 || workspace.session.isInGesture()) return;
    const auto* p = workspace.scene.pattern (known.pattern);
    if (p == nullptr || p->number != workspace.selection.pattern()) { dismiss(); return remember(); }
    if (p->edition == known.edition) return;

    const auto steps = workspace.session.stepsSince (workspace.session.revision() - 1);
    const bool isByHand = ! steps.empty() && steps.back().author == "user" && ! steps.back().isReversal;
    const bool isSame = p->notes == known.notes && p->length == known.length;
    const int clip = workspace.target().clip;
    const auto* item = workspace.scene.clip (clip);

    if (isSame) answered.erase (offered);           // the change was taken back, so the next is the first again
    if (isSame || p->uses < 2 || item == nullptr || item->pattern != p->number || ! isByHand)
    {
        dismiss();
        return remember();
    }

    if (offered == clip) return;                    // more changes of the same clip, all of which it can take
    if (! answered.insert (clip).second) return remember();

    offered = clip;
    text = p->uses == 2 ? juce::String ("The linked clip changed too") : juce::String (p->uses - 1) + " linked clips changed too";
    presence.jump (0.0);
    presence.fadeTo (1.0, motion::time::appear);
    setAlpha (0.0f);
    setVisible (true);
    if (onChanged) onChanged();
}

void LinkOffer::dismiss()
{
    if (std::exchange (offered, 0) == 0) return;
    setVisible (false);
    remember();
    if (onChanged) onChanged();
}

/** The clip takes the notes as they are now, and the pattern of the others gets its former ones back. */
void LinkOffer::accept()
{
    const ClipRef clip { offered };
    auto before = known;
    if (const auto* p = workspace.scene.pattern (known.pattern)) for (auto& [channel, notes] : p->notes) before.notes[channel];

    const auto done = workspace.session.apply ("Change only this clip", "user", [&] (commands::Transaction& t) -> Status
    {
        const auto own = commands::ClipUnique::run (t, { { clip } });
        if (! own) return own.error();

        const Ref others { Kind::pattern, before.pattern };
        commands::Notes notes;
        notes.values = before.notes;
        if (const auto set = commands::NotesSet::run (t, { { others }, notes }); ! set) return set;
        const auto length = commands::findProperty (t.project, others, "len");
        return length ? commands::setProperty (t, others, *length, notation::printTicks (before.length)) : Status (length.error());
    });

    if (! done) return workspace.report (done.error());
    dismiss();
    if (const auto* now = workspace.scene.clip (clip.number)) workspace.selection.selectClip (now->number, now->owner, now->pattern);
}

//==============================================================================
void LinkOffer::frame (double seconds)
{
    if (! presence.isMoving()) return steps.rest();
    presence.step (steps.next (seconds), 0.01);
    setAlpha ((float) presence.value());
}

int LinkOffer::idealWidth() const       { return 10 + juce::roundToInt (std::ceil (textWidth (text, TextStyle::small))) + 10 + only.idealWidth() + 2 + 22 + 3; }

void LinkOffer::resized()
{
    auto area = getLocalBounds().reduced (3);
    close.setBounds (area.removeFromRight (22));
    area.removeFromRight (2);
    only.setBounds (area.removeFromRight (only.idealWidth()));
}

void LinkOffer::paint (juce::Graphics& g)
{
    drawFloating (g, getLocalBounds().toFloat());
    g.setColour (color::text);
    drawText (g, text, TextStyle::small, getLocalBounds().withTrimmedLeft (10).withRight (only.getX() - 6));
}
}
