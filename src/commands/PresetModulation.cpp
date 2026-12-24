#include "PresetModulation.h"
#include "commands/DeviceCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/Properties.h"
#include "commands/Routing.h"
#include "modulation/Modulator.h"
#include <numeric>
#include <set>

namespace daw::commands
{
using modulation::Modulator;
using presets::Preset;

namespace
{
constexpr int numMacros = 8;
constexpr std::size_t mostModulators = 32;

/** What parts of a preset are called in its text, and what they are in the project. */
using Parts = std::vector<std::pair<std::string, Ref>>;

struct Target
{
    Ref ref;
    PropertyInfo property;
    te::AutomatableParameter* parameter;
};

std::string macroName (int number)      { return "macro" + std::to_string (number); }

Modulator* modulatorAt (const Project& p, Ref ref)      { return dynamic_cast<Modulator*> (p.modulator (ref.number)); }
Ref refOf (const te::Modifier& m)                       { return { Kind::modulator, Project::numberOf (m.state) }; }
bool isMacro (const Modulator& m)                       { return m.type() == modulation::Type::macro; }

te::EditItemID idOf (const Project& p, Ref ref)
{
    const auto* owner = p.parameterOwner (ref);
    return owner != nullptr ? owner->itemID : te::EditItemID();
}

Result<Target> findTarget (const Project& p, const Parts& parts, const std::string& part, const std::string& setting)
{
    const auto found = std::ranges::find (parts, part, &Parts::value_type::first);
    if (found == parts.end()) return Error { "there is no " + part };
    const auto property = findProperty (p, found->second, setting);
    if (! property) return property.error();
    auto* parameter = parameterOf (p, found->second, *property);
    if (parameter == nullptr) return Error { part + "." + setting + " can't be moved" };
    return Target { found->second, *property, parameter };
}

float levelOf (const te::AutomatableParameter& p, float value)      { return p.valueRange.convertTo0to1 (p.valueRange.snapToLegalValue (value)); }

/** Rounded to five digits, so that 4kHz doesn't come back as 3999.9998Hz. */
std::string printLevel (const PropertyInfo& property, const te::AutomatableParameter& p, float level)
{
    const auto value = p.valueRange.snapToLegalValue (p.valueRange.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, level)));
    return property.automation->print (p, (float) juce::String (value, 4, true).getDoubleValue());
}

/** How far a macro at this position has moved something, as a share of the whole way. */
float shareAt (float position, float bend)      { return te::AutomatableParameter::mapModifierValue (position, 0.0f, 1.0f, bend); }

/** The bend with which a macro at this position has gone this share of the way, or as near as a bend can get. */
float bendFor (float position, float share)
{
    if (position <= 0.0f || position >= 1.0f) return 0.0f;
    const float middle = (share - position * position) / (2.0f * position * (1.0f - position));      // of a quadratic Bezier curve from 0 to 1
    return 0.5f - std::clamp (middle, 0.0f, 1.0f);
}

/** Where a macro has to stand for all its targets to be where the preset has them, each some share of
    its own way. Bends make up for the differences; where they can't, the error is spread evenly. */
float positionFor (const std::vector<float>& shares)
{
    const auto [low, high] = std::ranges::minmax (shares);
    if (high - low < 1.0e-4f) return shares.front();

    float best = 0, leastCost = std::numeric_limits<float>::max();
    for (int i = 0; i <= 1000; ++i)
    {
        const float position = (float) i / 1000.0f;
        float error = 0, bending = 0;

        for (float share : shares)
        {
            error = std::max (error, std::abs (shareAt (position, bendFor (position, share)) - share));
            bending += (share - position) * (share - position);
        }

        if (const float cost = std::max (0.0f, error - 0.001f) * 100.0f + bending; cost < leastCost)
        {
            leastCost = cost;
            best = position;
        }
    }

    return best;
}

//==============================================================================
Result<Ref> addModulator (Transaction& t, Ref channel, const std::string& type)
{
    const auto added = ModAdd::run (t, { { channel }, type, {} });
    if (! added) return added.error();
    return Ref (*added);
}

Status connectMacro (Transaction& t, const Parts& parts, const Preset::Macro& macro)
{
    auto& modulator = *modulatorAt (t.project, std::ranges::find (parts, macroName (macro.number), &Parts::value_type::first)->second);
    struct Way { te::AutomatableParameter* parameter; float now, from, amount; };
    std::vector<Way> ways;
    std::vector<float> shares;

    for (auto& target : macro.targets)
    {
        const auto found = findTarget (t.project, parts, target.device, target.setting);
        if (! found) return found.error();
        const auto from = found->property.automation->read (*found->parameter, target.from), to = found->property.automation->read (*found->parameter, target.to);
        if (! from) return from.error();
        if (! to) return to.error();

        auto& p = *found->parameter;
        const Way way { &p, levelOf (p, p.getCurrentExplicitValue()), levelOf (p, *from), levelOf (p, *to) - levelOf (p, *from) };
        if (way.amount == 0.0f) continue;
        ways.push_back (way);
        shares.push_back (std::clamp ((way.now - way.from) / way.amount, 0.0f, 1.0f));
    }

    if (ways.empty()) return Ok {};
    const float position = positionFor (shares);
    setParameter (t, *modulator.parameters()[modulation::MacroParameter::value], position * 100.0f);

    // Settings keep their values from the preset, so the way starts before them and goes beyond.
    for (std::size_t i = 0; i < ways.size(); ++i)
    {
        const float bend = bendFor (position, shares[i]);
        if (connect (*ways[i].parameter, modulator, -ways[i].amount * shareAt (position, bend), ways[i].amount, bend) == nullptr)
            return Error { "it can't be connected" };
    }

    return Ok {};
}

/** Reads "wavetable.filter1.cutoff 40% curve=0.5". */
Status connectRoute (Transaction& t, const Parts& parts, Ref modulator, const std::string& text)
{
    const auto words = juce::StringArray::fromTokens (juce::String::fromUTF8 (text.c_str()), false);
    const auto place = words[0].upToFirstOccurrenceOf (".", false, false).toStdString(), setting = words[0].fromFirstOccurrenceOf (".", false, false).toStdString();
    const auto amount = parseNumber (words[1].toStdString(), Unit::percent);
    const auto curve = words.size() > 2 && words[2].startsWith ("curve=") ? parseNumber (words[2].substring (6).toStdString(), Unit::none) : Result<double> (0.0);
    if (! amount || ! curve || words.size() > 3 || (words.size() == 3 && ! words[2].startsWith ("curve=")))
        return Error { "'" + text + "' is not a route; write device.setting 40%" };
    if (std::abs (*amount) > 100 || std::abs (*curve) > 1) return Error { "'" + text + "' goes too far" };

    const auto target = findTarget (t.project, parts, place, setting);
    if (! target) return target.error();
    const auto routed = ModRoute::run (t, { { modulator.number }, { target->ref, setting }, *amount, {}, *curve });
    return routed ? Status (Ok {}) : Status (routed.error());
}

//==============================================================================
/** The modulators on the track that move the chain, directly or through each other. */
std::vector<Modulator*> modulatorsMoving (const Project& p, const DeviceChain& chain)
{
    std::set<te::EditItemID> moved;
    for (auto d : chain.devices) moved.insert (idOf (p, d));
    std::set<Modulator*> found;

    for (bool isNew = true; std::exchange (isNew, false);)
        for (auto* m : p.modulatorsOn (chain.channel))
            if (auto* modulator = dynamic_cast<Modulator*> (m); modulator != nullptr && ! found.contains (modulator))
                if (std::ranges::any_of (te::getAllParametersBeingModifiedBy (p.edit(), *modulator), [&] (auto* target) { return moved.contains (target->getOwnerID()); }))
                {
                    found.insert (modulator);
                    moved.insert (modulator->itemID);
                    isNew = true;
                }

    std::vector<Modulator*> inOrder;
    for (auto* m : p.modulatorsOn (chain.channel))
        if (auto* modulator = dynamic_cast<Modulator*> (m); found.contains (modulator)) inOrder.push_back (modulator);
    return inOrder;
}

float positionOf (const Modulator& macro, Ref channel, const Project&);

/** What the macros on a track add to a setting now. */
float addedByMacros (const te::AutomatableParameter& target, Ref channel, const Project& p)
{
    float sum = 0;
    for (auto* m : p.modulatorsOn (channel))
        if (const auto* macro = dynamic_cast<Modulator*> (m); macro != nullptr && isMacro (*macro))
            if (const auto a = assignmentOf (target, *macro))
                sum += te::AutomatableParameter::mapModifierValue (positionOf (*macro, channel, p), a->offset, a->value, a->curve);

    return sum;
}

/** From 0 to 1. Another macro can move it. */
float positionOf (const Modulator& macro, Ref channel, const Project& p)
{
    const auto& value = *macro.parameters()[modulation::MacroParameter::value];
    return juce::jlimit (0.0f, 1.0f, value.getCurrentExplicitValue() / 100.0f + addedByMacros (value, channel, p));
}

/** Each macro keeps its number from the preset it came with. New ones get those without a fixed meaning first. */
int freeNumber (const std::set<int>& taken)
{
    for (int n : { 5, 6, 7, 8, 1, 2, 3, 4 })
        if (! taken.contains (n)) return n;
    return 0;
}

struct Writer
{
    const Project& project;
    Ref channel;
    Parts parts;
    bool leftOutTargets = false;

    /** The targets that are in the preset: what they are called there, and their properties. */
    template <typename Function>
    void forEachTarget (Modulator& m, Function&& function)
    {
        for (auto* parameter : te::getAllParametersBeingModifiedBy (project.edit(), m))
        {
            const auto part = std::ranges::find_if (parts, [&] (auto& known) { return idOf (project, known.second) == parameter->getOwnerID(); });
            const auto property = part != parts.end() ? findProperty (project, part->second, parameter->paramID.toStdString()) : Result<PropertyInfo> (Error {});
            if (! property || ! property->automation) { leftOutTargets = true; continue; }
            function (part->first, *property, *parameter, *assignmentOf (*parameter, m));
        }
    }

    Preset::Macro macro (Modulator& m, int number)
    {
        // The name ends at a colon in the text.
        const auto name = m.getName().replaceCharacters (":\r\n", "   ").trim();
        Preset::Macro result { number, name.isNotEmpty() ? name.toStdString() : "Macro", {} };
        const float position = positionOf (m, channel, project);

        forEachTarget (m, [&] (const std::string& part, const PropertyInfo& property, te::AutomatableParameter& p, const auto& a)
        {
            const auto print = [&] (float level) { return printLevel (property, p, level); };
            const float now = levelOf (p, p.getCurrentExplicitValue()) + addedByMacros (p, channel, project);
            const float from = now - te::AutomatableParameter::mapModifierValue (position, 0.0f, a.value, a.curve);
            result.targets.push_back ({ part, property.name, print (from), print (from + a.value) });
        });

        return result;
    }

    Preset::Modulator modulator (Modulator& m, const std::string& name)
    {
        Preset::Modulator result { name, std::string (m.typeInfo().id), {} };
        const auto ref = refOf (m);
        if (m.state.hasProperty (ids::name)) result.settings.emplace_back ("name", m.getName().replaceCharacters ("\r\n", "  ").toStdString());

        std::set<std::string_view> atDefault { "source" };
        for (auto* p : m.parameters())
            if (p->getCurrentExplicitValue() == p->info.defaultValue && addedByMacros (*p, channel, project) == 0.0f) atDefault.insert (p->info.id);

        for (auto& property : modulatorProperties (project, ref))
            if (const auto value = valueWithMacros (project, ref, property); ! atDefault.contains (property.name) && ! value.empty())
                result.settings.emplace_back (property.name, value);

        forEachTarget (m, [&] (const std::string& part, const PropertyInfo& property, te::AutomatableParameter&, const auto& a)
        {
            result.settings.emplace_back ("route", part + "." + property.name + " " + printNumber (a.value.get() * 100.0, Unit::percent)
                                                     + (a.curve.get() != 0 ? " curve=" + printNumber (a.curve.get() * 2.0) : ""));
        });

        return result;
    }
};
}

//==============================================================================
Status addModulation (Transaction& t, const DeviceChain& chain, const Preset& preset)
{
    Parts parts;
    const auto names = preset.deviceNames();
    for (std::size_t i = 0; i < names.size(); ++i) parts.emplace_back (names[i], chain.devices[i]);

    // All of them first, because they can move each other.
    for (auto& macro : preset.macros)
    {
        const auto ref = addModulator (t, chain.channel, "macro");
        if (! ref) return ref.error();
        auto& state = t.project.modulator (ref->number)->state;
        state.setProperty (ids::name, juce::String::fromUTF8 (macro.name.c_str()), &t.project.undo());
        state.setProperty (ids::macroNumber, macro.number, &t.project.undo());
        parts.emplace_back (macroName (macro.number), *ref);
    }

    for (auto& modulator : preset.modulators)
    {
        const auto ref = addModulator (t, chain.channel, modulator.type);
        if (! ref) return ref.error();
        parts.emplace_back (modulator.name, *ref);
    }

    const auto wrong = [&] (const std::string& name, const Status& status) { return Error { "the preset '" + preset.name + "' has a wrong " + name + ": " + status.error().message }; };

    for (std::size_t i = 0; i < preset.modulators.size(); ++i)
    {
        auto& modulator = preset.modulators[i];
        const auto ref = parts[names.size() + preset.macros.size() + i].second;

        for (auto& [name, value] : modulator.settings)
        {
            if (name == "route") continue;
            const auto property = findProperty (t.project, ref, name);
            if (! property || name == "source") { t.notice ("the preset's " + modulator.name + " has a setting this version doesn't know: " + name); continue; }
            if (auto status = setProperty (t, ref, *property, value); ! status) return wrong (modulator.name, status);
        }
    }

    // A macro can move a modulator, so its settings have to be there before.
    for (auto& macro : preset.macros)
        if (auto status = connectMacro (t, parts, macro); ! status) return wrong (macro.name, status);

    for (std::size_t i = 0; i < preset.modulators.size(); ++i)
        for (auto& [name, value] : preset.modulators[i].settings)
            if (name == "route")
                if (auto status = connectRoute (t, parts, parts[names.size() + preset.macros.size() + i].second, value); ! status) return wrong (preset.modulators[i].name, status);

    return checkForLoops (t.project);
}

void removeModulation (Transaction& t, const DeviceChain& chain)
{
    auto unused = modulatorsMoving (t.project, chain);
    std::vector<te::Modifier::Ptr> used;
    std::set<te::EditItemID> going;
    for (auto d : chain.devices) going.insert (idOf (t.project, d));
    for (auto* m : unused)       going.insert (m->itemID);

    const auto movesMore = [&] (Modulator* m)
    {
        return std::ranges::any_of (te::getAllParametersBeingModifiedBy (t.project.edit(), *m), [&] (auto* target) { return ! going.contains (target->getOwnerID()); });
    };

    // One that stays keeps those that move it.
    for (auto next = unused.begin(); (next = std::ranges::find_if (unused, movesMore)) != unused.end(); unused.erase (next))
    {
        going.erase ((*next)->itemID);
        used.emplace_back (*next);
    }

    for (auto& m : used)
    {
        for (auto* target : te::getAllParametersBeingModifiedBy (t.project.edit(), *m))
            if (going.contains (target->getOwnerID())) target->removeModifier (*assignmentOf (*target, *m));
        t.changed (refOf (*m), "routes");
    }

    std::vector<te::Modifier::Ptr> last (unused.begin(), unused.end());
    for (auto& m : last)
    {
        t.removed (refOf (*m));
        m->remove();
    }
}

void readModulation (Transaction& t, const DeviceChain& chain, Preset& preset)
{
    Writer writer { t.project, chain.channel, {} };
    const auto names = preset.deviceNames();
    for (std::size_t i = 0; i < names.size(); ++i) writer.parts.emplace_back (names[i], chain.devices[i]);

    const auto moving = modulatorsMoving (t.project, chain);
    std::set<int> taken;
    std::vector<std::pair<Modulator*, int>> macros;
    std::vector<std::string> leftOut;

    // Those that have a number keep it.
    for (auto* m : moving)
        if (isMacro (*m))
        {
            const int number = m->state.getProperty (ids::macroNumber, 0);
            macros.emplace_back (m, number >= 1 && number <= numMacros && taken.insert (number).second ? number : 0);
        }

    for (auto& [m, number] : macros)
    {
        if (number == 0) number = freeNumber (taken);
        taken.insert (number);
        if (number == 0) leftOut.push_back (refOf (*m).toString());
    }

    std::vector<std::pair<Modulator*, std::string>> others;
    for (auto* m : moving)
    {
        if (isMacro (*m)) continue;
        if (others.size() == mostModulators) { leftOut.push_back (refOf (*m).toString()); continue; }
        others.emplace_back (m, "m" + std::to_string (others.size() + 1));
        writer.parts.emplace_back (others.back().second, refOf (*m));

        if (m->state.hasProperty (te::IDs::source) && m->sourceTrack() != m->track()->itemID)
            t.notice (refOf (*m).toString() + " follows another track; in the preset it follows its own");
    }

    std::ranges::sort (macros, {}, &std::pair<Modulator*, int>::second);
    for (auto& [m, number] : macros)
        if (number > 0)
            if (auto macro = writer.macro (*m, number); ! macro.targets.empty()) preset.macros.push_back (std::move (macro));

    // Only now, because other modulators can move a macro in a preset, but macros can't.
    for (auto& [m, number] : macros) if (std::ranges::count (preset.macros, number, &Preset::Macro::number) > 0) writer.parts.emplace_back (macroName (number), refOf (*m));
    for (auto& [m, name] : others)   preset.modulators.push_back (writer.modulator (*m, name));

    // A modulator somewhere else can move the chain too.
    for (auto d : chain.devices)
        for (auto* parameter : t.project.parameterOwner (d)->getAutomatableParameters())
            for (auto& m : modulation::modulatorsOf (*parameter))
                if (channelOf (t.project, *m) != chain.channel && std::ranges::count (leftOut, refOf (*m).toString()) == 0)
                    leftOut.push_back (refOf (*m).toString());

    if (! leftOut.empty())
        t.notice ("left out " + std::accumulate (std::next (leftOut.begin()), leftOut.end(), leftOut.front(), [] (auto all, auto& name) { return all + ", " + name; })
                    + ", as a preset holds modulators of its own track, with up to 8 macros and " + std::to_string (mostModulators) + " others");
    if (writer.leftOutTargets) t.notice ("some of the modulators also move something outside the preset; that was left out");
}

std::string valueWithMacros (const Project& p, Ref ref, const PropertyInfo& property)
{
    auto* parameter = parameterOf (p, ref, property);
    if (parameter == nullptr || ! parameter->hasActiveModifierAssignments()) return property.get (p, ref);

    const auto channel = ref.kind == Kind::device ? channelOf (p, *p.device (ref.number)) : channelOf (p, *modulatorAt (p, ref));
    const float added = addedByMacros (*parameter, channel, p);
    if (std::abs (added) < 1.0e-6f) return property.get (p, ref);       // as it was written
    return printLevel (property, *parameter, levelOf (*parameter, parameter->getCurrentExplicitValue()) + added);
}
}
