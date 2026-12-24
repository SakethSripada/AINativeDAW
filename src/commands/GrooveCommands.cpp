#include "GrooveCommands.h"
#include "commands/Properties.h"
#include "model/Feel.h"
#include "model/Patterns.h"

namespace daw::commands
{
namespace
{
juce::ValueTree settingsOf (const Project& p, Ref ref)
{
    return ref.kind == Kind::pattern ? patterns::find (p, ref.number) : p.edit().state.getChildWithName (ids::project);
}

std::string swingText (const Project& p, Ref ref)
{
    const auto amount = swingOf (settingsOf (p, ref));
    if (! amount) return ref.kind == Kind::song ? "0%" : "song";
    return printNumber (*amount, Unit::percent);
}

/** "song" or nothing takes a pattern's own away. */
Status setSwing (Transaction& t, Ref ref, const std::string& text)
{
    auto tree = settingsOf (t.project, ref);

    if (ref.kind == Kind::pattern && text == "song")
    {
        tree.removeProperty (ids::swing, &t.project.undo());
        return Ok {};
    }

    const auto amount = parseNumber (text, Unit::percent);
    if (! amount) return ref.kind == Kind::song ? amount.error() : Error { amount.error().message + ", or song" };
    if (*amount < 0 || *amount > 100) return Error { "'" + text + "' is outside 0..100%" };
    if (*amount > 0 && *amount < 1) return Error { "'" + text + "' can't be heard; swing is in percent, so write " + printNumber (*amount * 100.0) + " for " + printNumber (*amount * 100.0, Unit::percent) };
    tree.setProperty (ids::swing, *amount, &t.project.undo());
    return Ok {};
}

Status setGroove (Transaction& t, Ref ref, const std::string& text)
{
    auto tree = settingsOf (t.project, ref);
    const auto groove = notation::parseGroove (text == "none" ? "" : text);
    if (! groove) return groove.error();
    if (groove->steps.empty()) tree.removeProperty (ids::groove, &t.project.undo());
    else                       tree.setProperty (ids::groove, juce::String (notation::printGroove (*groove)), &t.project.undo());
    return Ok {};
}

std::string grooveText (const Project& p, Ref ref)
{
    const auto text = settingsOf (p, ref)[ids::groove].toString();
    return text.isEmpty() ? "none" : text.toStdString();
}

constexpr const char* grooveDoc = "How late each sixteenth plays, in % of a step, and its loudness: 0 12/80 -4 12/80, over and over; or none. Goes before swing. See groove.take";
}

Result<Ok> GrooveTake::run (Transaction& t, const Args& a)
{
    juce::ValueTree from;
    if (a.from.ref.kind == Kind::pattern) from = patterns::find (t.project, a.from.ref.number);
    else if (const auto clip = patterns::findPlacement (t.project, a.from.ref.number)) from = clip->pattern;
    if (! from.isValid()) return Error { t.project.exists (a.from.ref) ? a.from.ref.toString() + " is an audio clip; a groove is taken from notes" : "there is no " + a.from.ref.toString() };

    std::vector<notation::Note> notes;
    for (auto& [channel, list] : patterns::notesIn (t.project, from))
        if (! a.track || a.track->number == channel) notes.insert (notes.end(), list.begin(), list.end());
    if (notes.empty()) return Error { "there are no notes to take a groove from" };

    const Ref to = a.to ? Ref (*a.to) : Ref { Kind::song };
    if (a.to && ! t.project.exists (to)) return Error { "there is no " + to.toString() };
    const auto groove = notation::takeGroove (notes, patterns::ticksPerBar (t.project, from));
    return setProperty (t, to, *Registry::get().findProperty (to.kind, "groove"), notation::printGroove (groove)) ? Result<Ok> (Ok {}) : Error { "the groove can't be used" };
}

void addGrooveCommands (Registry& r)
{
    r.add<GrooveTake>();

    r.add (textProperty (Kind::song, "swing", "How late every second step plays: 100% is half a step, 67% triplets. The notes don't change, and an arp has a swing of its own", swingText, setSwing));
    r.add (textProperty (Kind::pattern, "swing", "Swing of this pattern in percent, or song for the song's", swingText, setSwing));

    r.add (choiceProperty (Kind::song, "swingStep", "Which steps swing, in notes of this length", { "1/16", "1/8" },
        [] (const Project& p, Ref) { return swingStepOf (p.edit()) > notation::ticksPerBeat / 4 ? 1 : 0; },
        [] (Transaction& t, Ref ref, int choice)
        {
            settingsOf (t.project, ref).setProperty (ids::swingStep, (juce::int64) (notation::ticksPerBeat / (choice == 1 ? 2 : 4)), &t.project.undo());
        }));

    r.add (textProperty (Kind::song, "groove", grooveDoc, grooveText, setGroove));
    r.add (textProperty (Kind::pattern, "groove", grooveDoc, grooveText, setGroove));

    r.add (numberProperty (Kind::track, "swing", "How much of the swing or groove this track takes: 0 stays on the grid", { 0, 200, Unit::percent },
        [] (const Project& p, Ref ref) { return shareOfSwing (*p.track (ref.number)); },
        [] (Transaction& t, Ref ref, double value) { t.project.track (ref.number)->state.setProperty (ids::swing, value, &t.project.undo()); }));
}
}
