#include "Registry.h"
#include "base/OldNames.h"
#include "commands/AudioCommands.h"
#include "commands/AudioEditCommands.h"
#include "commands/AutomationCommands.h"
#include "commands/ChopCommands.h"
#include "commands/ClipCommands.h"
#include "commands/CompareCommand.h"
#include "commands/ControllerCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/GrooveCommands.h"
#include "commands/MashupCommands.h"
#include "commands/MidiFileCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/NoteCommands.h"
#include "commands/NoteToolCommands.h"
#include "commands/PatternCommands.h"
#include "commands/PluginCommands.h"
#include "commands/PluginLibraryCommands.h"
#include "commands/PresetCommands.h"
#include "commands/PrintNotesCommand.h"
#include "commands/RenderCommands.h"
#include "commands/AutomationCommands.h"
#include "commands/SectionCommands.h"
#include "commands/SendCommands.h"
#include "commands/SoloCommands.h"
#include "commands/SongCommands.h"
#include "commands/SoundCommands.h"
#include "commands/DrumCommands.h"
#include "commands/ReadyPatternCommands.h"
#include "commands/SoundUse.h"
#include "commands/TrackCommands.h"
#include "commands/WarpCommands.h"

namespace daw::commands
{
const Registry& Registry::get()
{
    static const Registry registry = []
    {
        Registry r;
        addSongCommands (r);
        addTrackCommands (r);
        addSoloCommands (r);
        addPatternCommands (r);
        addClipCommands (r);
        addAudioCommands (r);
        addWarpCommands (r);
        addAudioEditCommands (r);
        addRenderCommands (r);
        addMashupCommands (r);
        addControllerCommands (r);
        addChopCommands (r);
        addNoteCommands (r);
        addNoteToolCommands (r);
        addGrooveCommands (r);
        addMidiFileCommands (r);
        addDeviceCommands (r);
        addPrintNotesCommand (r);
        addCompareCommand (r);
        addPresetCommands (r);
        addPluginLibraryCommands (r);
        addPluginCommands (r);
        addSoundCommands (r);
        addSoundUseCommands (r);
        addDrumCommands (r);
        addReadyPatternCommands (r);
        addSendCommands (r);
        addAutomationCommands (r);
        addModulationCommands (r);
        addSectionCommands (r);
        return r;
    }();

    return registry;
}

void Registry::add (PropertyInfo info)
{
    jassert (findProperty (info.kind, info.name) == nullptr);
    propertyList.push_back (std::move (info));
}

const CommandInfo* Registry::findCommand (std::string_view id) const
{
    for (auto& c : commandList)
        if (c.id == id)
            return &c;

    const auto now = currentName (id);
    return now != id ? findCommand (now) : nullptr;
}

const PropertyInfo* Registry::findProperty (Kind kind, std::string_view name) const
{
    for (auto& p : propertyList)
        if (p.kind == kind && p.name == name)
            return &p;

    const auto now = currentName (name);
    return now != name ? findProperty (kind, now) : nullptr;
}

std::string CommandInfo::signature() const
{
    std::string text = id + "(";

    for (auto& a : arguments)
    {
        if (&a != &arguments.front()) text += ", ";
        text += a.name + (a.isOptional ? "?:" : ":") + a.type + (a.isList ? "..." : "");

        if (a.min != a.max)
            text += " " + printNumber (a.min) + ".." + printNumber (a.max, a.unit);
    }

    return text + ")" + (result ? " -> " + std::string (kindName (*result)) : "");
}

namespace detail
{
const script::Expression* findArgument (const ArgumentList& given, std::string_view name, std::size_t place)
{
    for (std::size_t i = 0; i < given.size(); ++i)
        if (given[i].name == name || (given[i].name.empty() && i == place))
            return &given[i].value;

    return nullptr;
}

Status checkNames (const ArgumentList& given, const std::vector<ArgumentInfo>& infos)
{
    std::vector<std::string> names, used;
    for (auto& info : infos) names.push_back (info.name);

    for (std::size_t i = 0; i < given.size(); ++i)
    {
        if (given[i].name.empty() && i >= infos.size())
            return Error { "takes at most " + std::to_string (infos.size()) + " arguments" };

        const auto name = given[i].name.empty() ? names[i] : given[i].name;

        if (std::find (names.begin(), names.end(), name) == names.end())
        {
            std::string list;
            for (auto& n : names) list += (list.empty() ? "" : ", ") + n;
            return Error { "has no argument '" + name + "'; it takes " + list };
        }

        if (std::find (used.begin(), used.end(), name) != used.end())
            return Error { "is given '" + name + "' twice" };

        used.push_back (name);
    }

    return Ok {};
}

Status checkRange (double value, double min, double max, Unit unit)
{
    if (min != max && (value < min || value > max))
        return Error { printNumber (value, unit) + " is outside " + printNumber (min) + ".." + printNumber (max, unit) };

    return Ok {};
}
}
}
