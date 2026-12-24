#include "SoloCommands.h"
#include "commands/Properties.h"

namespace daw::commands
{
namespace
{
/** Track numbers as they are kept in the project: "3 5". */
juce::String toText (const std::set<int>& tracks)
{
    juce::StringArray numbers;
    for (int n : tracks) numbers.add (juce::String (n));
    return numbers.joinIntoString (" ");
}

std::set<int> fromText (const juce::String& text)
{
    std::set<int> tracks;
    for (auto& number : juce::StringArray::fromTokens (text, false)) if (number.isNotEmpty()) tracks.insert (number.getIntValue());
    return tracks;
}

std::set<int> soloed (const Project& p)
{
    std::set<int> tracks;
    for (auto* t : p.tracks()) if ((bool) t->state[te::IDs::solo]) tracks.insert (Project::numberOf (t->state));
    return tracks;
}

void setSolos (Transaction& t, const std::set<int>& wanted)
{
    for (auto* track : t.project.tracks())
    {
        const int number = Project::numberOf (track->state);
        const bool isOn = track->state[te::IDs::solo], shouldBe = wanted.count (number) > 0;
        if (isOn == shouldBe) continue;
        track->state.setProperty (te::IDs::solo, shouldBe, &t.project.undo());
        t.changed ({ Kind::track, number }, "solo", isOn ? "on" : "off", shouldBe ? "on" : "off");
    }
}

juce::ValueTree memoryOf (const Project& p)     { return p.edit().state.getChildWithName (ids::project); }

void forget (Transaction& t)
{
    auto memory = memoryOf (t.project);
    for (auto& name : { ids::isolated, ids::solosBefore }) memory.removeProperty (name, &t.project.undo());
}
}

Result<Ok> TrackIsolate::run (Transaction& t, const Args& a)
{
    std::set<int> wanted;

    for (auto ref : a.tracks)
    {
        if (t.project.track (ref.number) == nullptr) return Error { "there is no " + Ref (ref).toString() };
        wanted.insert (ref.number);
    }

    // Solos that were set by hand since then are what there was before.
    auto memory = memoryOf (t.project);
    const auto now = soloed (t.project);
    const bool isIsolated = memory.hasProperty (ids::isolated) && fromText (memory[ids::isolated].toString()) == now;

    if (isIsolated && wanted == now)
    {
        const auto before = fromText (memory[ids::solosBefore].toString());
        forget (t);
        setSolos (t, before);
        return Ok {};
    }

    if (! isIsolated) memory.setProperty (ids::solosBefore, toText (now), &t.project.undo());
    memory.setProperty (ids::isolated, toText (wanted), &t.project.undo());
    setSolos (t, wanted);
    return Ok {};
}

Result<Ok> TrackUnsolo::run (Transaction& t, const Args&)
{
    forget (t);
    setSolos (t, {});
    return Ok {};
}

void addSoloCommands (Registry& r)
{
    r.add<TrackIsolate>();
    r.add<TrackUnsolo>();
}
}
