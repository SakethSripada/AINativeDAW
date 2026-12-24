#include "CompareCommand.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"

namespace daw::commands
{
namespace
{
/** What tells the two states apart: every setting, but not whether the device is on or what it listens to. */
juce::String readState (const Project& project, const te::Plugin& device, Ref ref)
{
    auto* settings = new juce::DynamicObject();
    for (auto& p : parameterProperties (device)) settings->setProperty (juce::Identifier (juce::String (p.name)), juce::String::fromUTF8 (p.get (project, ref).c_str()));
    return juce::JSON::toString (juce::var (settings), true);
}

Status writeState (Transaction& t, const te::Plugin& device, Ref ref, const juce::String& text)
{
    const auto settings = juce::JSON::parse (text);
    for (auto& p : parameterProperties (device))
    {
        const auto& value = settings[juce::Identifier (juce::String (p.name))];
        if (value.isVoid()) continue;
        const auto wanted = value.toString().toStdString();
        if (wanted == p.get (t.project, ref)) continue;
        if (auto status = setProperty (t, ref, p, wanted); ! status) return Error { p.name + ": " + status.error().message };
    }

    return Ok {};
}

/** The sound that an instrument plays, as text. See ids::soundId. */
juce::String soundIn (const juce::ValueTree& state)
{
    return state.hasProperty (ids::soundId) ? state[ids::soundId].toString() + "\n" + state[ids::soundName].toString() + "\n" + state[ids::soundKind].toString() : juce::String();
}

void setSound (juce::ValueTree& state, const juce::String& text, juce::UndoManager& undo)
{
    const auto lines = juce::StringArray::fromLines (text);
    int i = 0;
    for (auto* id : { &ids::soundId, &ids::soundName, &ids::soundKind })
        if (text.isEmpty()) state.removeProperty (*id, &undo); else state.setProperty (*id, lines[i++], &undo);
}
}

char comparedState (const te::Plugin& device)       { return device.state.hasProperty (ids::isInStateB) ? 'B' : 'A'; }

Result<Ok> DeviceCompare::run (Transaction& t, const Args& a)
{
    const Ref ref (a.device);
    const te::Plugin::Ptr device (t.project.device (a.device.number));
    if (device == nullptr) return Error { "there is no " + ref.toString() };
    if (const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (device.get()); builtIn == nullptr || builtIn->type() == nullptr)
        return Error { "only built-in devices have two states" };

    const auto wanted = juce::String (a.to).toUpperCase();
    if (wanted != "A" && wanted != "B") return Error { "the states of a device are A and B, not '" + a.to + "'" };

    const char now = comparedState (*device), next = (char) wanted[0];
    if (now == next) return a.copy ? Result<Ok> (Error { std::string ("the device is in ") + now + " already; copy to the other one" }) : Result<Ok> (Ok {});

    auto& state = device->state;
    auto& undo = t.project.undo();
    const auto here = readState (t.project, *device, ref), other = state[ids::otherState].toString();
    const auto preset = state[ids::presetName], otherPreset = state[ids::otherPreset];
    const auto sound = soundIn (state), otherSound = state[ids::otherSound].toString();

    state.setProperty (ids::otherState, here, &undo);
    state.setProperty (ids::otherPreset, preset, &undo);
    if (sound.isNotEmpty()) state.setProperty (ids::otherSound, sound, &undo);
    if (a.copy)
    {
        t.changed (a.device, std::string ("state ") + next, "", std::string ("a copy of ") + now);
        return Ok {};
    }

    if (next == 'B') state.setProperty (ids::isInStateB, true, &undo);
    else             state.removeProperty (ids::isInStateB, &undo);
    t.changed (a.device, "compare", std::string (1, now), std::string (1, next));
    if (other.isEmpty()) return Ok {};

    if (otherSound.isNotEmpty() && otherSound != sound) setSound (state, otherSound, undo);
    if (preset != otherPreset)
    {
        const auto nameOf = [] (const juce::var& v) { return v.toString().isEmpty() ? std::string ("none") : v.toString().toStdString(); };
        state.setProperty (ids::presetName, otherPreset, &undo);
        t.changed (a.device, "preset", nameOf (preset), nameOf (otherPreset));
    }

    if (auto status = writeState (t, *device, ref, other); ! status) return status.error();
    return Ok {};
}

void addCompareCommand (Registry& r)        { r.add<DeviceCompare>(); }
}
