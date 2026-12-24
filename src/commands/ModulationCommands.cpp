#include "ModulationCommands.h"
#include "base/Text.h"
#include "commands/DeviceCommands.h"
#include "commands/PluginCommands.h"
#include "commands/Properties.h"
#include "commands/Routing.h"
#include <set>

namespace daw::commands
{
using modulation::Modulator;
using modulation::Type;

namespace
{
/** Amounts are in the direction of the property, as "active" goes down when the bypass behind it goes up. */
float signOf (const PropertyInfo& p)    { return p.automation && p.automation->isReversed ? -1.0f : 1.0f; }
}

std::string printAmount (const PropertyInfo& property, const Assignment& a)
{
    const auto print = [sign = signOf (property)] (float amount) { return (sign * amount >= 0 ? "+" : "") + printNumber (std::round (sign * amount * 1000.0) / 10.0, Unit::percent); };
    const double curve = std::round (a.curve.get() * 200.0) / 100.0;
    return (a.offset.get() != 0 ? print (a.offset) + ".." : "") + print (a.offset + a.value) + (curve != 0 ? " curve=" + printNumber (curve) : "");
}

namespace
{
Error noSuch (Ref ref)      { return { "there is no " + ref.toString() }; }

Modulator* find (const Project& p, Ref ref)     { return dynamic_cast<Modulator*> (p.modulator (ref.number)); }
Ref refOf (const te::Modifier& m)               { return { Kind::modulator, Project::numberOf (m.state) }; }

/** The object and property that people know a parameter by. */
struct Name { Ref ref; PropertyInfo property; };

std::optional<Name> nameOf (const Project& p, const te::AutomatableParameter& parameter)
{
    const auto owner = parameter.getOwnerID();
    std::vector<Ref> places { { Kind::master } };
    for (auto* t : p.tracks()) places.push_back ({ Kind::track, Project::numberOf (t->state) });

    const auto matching = [&] (Ref ref) -> std::optional<Name>
    {
        const auto property = propertyBehind (p, ref, parameter);
        return property ? std::optional (Name { ref, *property }) : std::nullopt;
    };

    for (auto place : places)
    {
        if (auto* volume = p.volumeOf (place); volume != nullptr && volume->itemID == owner) return matching (place);

        for (auto* d : p.devicesOn (place))    if (d->itemID == owner) return matching ({ Kind::device, Project::numberOf (d->state) });
        for (auto* s : p.sendsOn (place))      if (s->itemID == owner) return matching ({ Kind::device, Project::numberOf (s->state) });
        for (auto* m : p.modulatorsOn (place)) if (m->itemID == owner) return matching (refOf (*m));
    }

    return {};
}

//==============================================================================
/** Fails if a modulator moves itself, directly or through others. */
Status checkForCycles (const Modulator& start)
{
    std::vector<const Modulator*> path;
    std::set<const Modulator*> seen;

    const std::function<bool (const Modulator&)> leadsBack = [&] (const Modulator& m)
    {
        if (! path.empty() && &m == &start) return true;
        if (! seen.insert (&m).second) return false;
        path.push_back (&m);

        for (auto* p : m.parameters())
            for (auto& source : modulation::modulatorsOf (*p))
                if (leadsBack (*source)) return true;

        path.pop_back();
        return false;
    };

    if (! leadsBack (start)) return Ok {};
    const auto describe = [] (const Modulator& m) { return m.getName().toStdString() + " (" + refOf (m).toString() + ")"; };
    auto names = describe (start);
    for (auto m = path.rbegin(); m != path.rend(); ++m) names += " > " + describe (**m);
    return Error { "this would make a loop: " + names };
}

struct Target
{
    PropertyInfo property;
    te::AutomatableParameter* parameter;
};

Result<Target> targetFor (const Project& p, const PropertyRef& target)
{
    const auto property = findProperty (p, target.ref, target.name);
    if (! property) return property.error();
    auto* parameter = parameterOf (p, target.ref, *property);
    if (parameter == nullptr) return Error { target.ref.toString() + "." + property->name + " can't be moved by a modulator" };
    return Target { *property, parameter };
}

void removeRoute (te::AutomatableParameter& target, Modulator& m)
{
    if (auto assignment = assignmentOf (target, m)) target.removeModifier (*assignment);
}
}

//==============================================================================
double Moved::amount() const    { return signOf (property) * (assignment->offset + assignment->value); }
double Moved::from() const      { return signOf (property) * assignment->offset; }
double Moved::curve() const     { return assignment->curve * 2.0; }

std::vector<Moved> movedBy (const Project& p, Modulator& m)
{
    std::vector<Moved> result;
    for (auto* target : te::getAllParametersBeingModifiedBy (p.edit(), m))
        if (auto name = nameOf (p, *target)) result.push_back ({ name->ref, std::move (name->property), assignmentOf (*target, m) });
    return result;
}

Ref channelOf (const Project& p, const Modulator& m)
{
    auto* track = m.track();
    return track == nullptr || track == p.edit().getMasterTrack() ? Ref { Kind::master } : Ref { Kind::track, Project::numberOf (track->state) };
}

Assignment::Ptr assignmentOf (const te::AutomatableParameter& target, const te::Modifier& m)
{
    for (auto& a : target.getAssignments())
        if (a->isForModifierSource (m)) return a;

    return {};
}

Assignment::Ptr connect (te::AutomatableParameter& target, Modulator& m, float offset, float amount, float bend)
{
    auto assignment = target.addModifier (m, amount, offset, bend);

    // The engine takes 0.5 for its default and doesn't store it, but then reads it as 0.
    if (assignment != nullptr) assignment->state.setProperty (te::IDs::curve, bend, nullptr);
    return assignment;
}

//==============================================================================
Result<ModulatorRef> ModAdd::run (Transaction& t, const Args& a)
{
    const auto* type = modulation::findType (a.type);

    if (type == nullptr)
    {
        std::string list;
        for (auto& known : modulation::types()) list += (list.empty() ? "" : ", ") + std::string (known.id);
        return Error { "there is no modulator '" + a.type + "'; there are " + list };
    }

    auto* track = a.on.ref.kind == Kind::master ? t.project.edit().getMasterTrack() : t.project.track (a.on.ref.number);
    if (track == nullptr || track->getModifierList() == nullptr) return noSuch (a.on.ref);

    auto state = Modulator::createState (type->type);
    if (a.name) state.setProperty (ids::name, juce::String (juce::CharPointer_UTF8 (a.name->c_str())), nullptr);
    const auto modulator = track->getModifierList()->insertModifier (state, -1, nullptr);
    if (modulator == nullptr) return Error { "the modulator could not be created" };

    const auto ref = t.project.assignRef (modulator->state, Kind::modulator);
    t.added (ref);
    return ModulatorRef { ref.number };
}

Result<Ok> ModRoute::run (Transaction& t, const Args& a)
{
    auto* modulator = find (t.project, a.modulator);
    if (modulator == nullptr) return noSuch (a.modulator);
    if (a.amount.has_value() == a.to.has_value()) return Error { "needs either an amount, such as 40%, or to, such as to=4kHz" };

    const auto target = targetFor (t.project, a.target);
    if (! target) return target.error();
    auto& parameter = *target->parameter;
    const float from = signOf (target->property) * (float) (a.from / 100.0);
    float amount = signOf (target->property) * (float) (a.amount.value_or (0.0) / 100.0) - from;

    if (a.to)
    {
        const auto value = target->property.automation->read (parameter, *a.to);
        if (! value) return Error { "to: " + value.error().message };
        amount = parameter.valueRange.convertTo0to1 (*value) - parameter.valueRange.convertTo0to1 (parameter.getCurrentExplicitValue()) - from;
    }

    // The engine's bends go from -0.5 to 0.5.
    const auto curve = (float) (a.curve * 0.5);
    auto assignment = assignmentOf (parameter, *modulator);
    const auto before = assignment != nullptr ? printAmount (target->property, *assignment) : std::string ("0%");

    if (assignment == nullptr)
    {
        if (modulator == dynamic_cast<Modulator*> (t.project.parameterOwner (a.target.ref))) return Error { Ref (a.modulator).toString() + " can't move itself" };
        assignment = connect (parameter, *modulator, from, amount, curve);
        if (assignment == nullptr) return Error { a.target.ref.toString() + "." + a.target.name + " can't be moved by a modulator" };
    }
    else
    {
        assignment->state.setProperty (te::IDs::value, amount, &t.project.undo());
        assignment->state.setProperty (te::IDs::offset, from, &t.project.undo());
        assignment->state.setProperty (te::IDs::curve, curve, &t.project.undo());
    }

    if (auto status = checkForCycles (*modulator); ! status) return status.error();
    if (auto status = checkForLoops (t.project); ! status) return status.error();
    t.changed (a.modulator, a.target.ref.toString() + "." + target->property.name, before, printAmount (target->property, *assignment));
    return Ok {};
}

Result<Ok> ModClear::run (Transaction& t, const Args& a)
{
    auto* modulator = find (t.project, a.modulator);
    if (modulator == nullptr) return noSuch (a.modulator);

    if (a.target)
    {
        const auto target = targetFor (t.project, *a.target);
        if (! target) return target.error();
        const auto assignment = assignmentOf (*target->parameter, *modulator);
        const auto name = a.target->ref.toString() + "." + target->property.name;
        if (assignment == nullptr) return Error { Ref (a.modulator).toString() + " doesn't move " + name };
        t.changed (a.modulator, name, printAmount (target->property, *assignment), "0%");
        removeRoute (*target->parameter, *modulator);
        return Ok {};
    }

    for (auto* parameter : te::getAllParametersBeingModifiedBy (t.project.edit(), *modulator)) removeRoute (*parameter, *modulator);
    t.changed (a.modulator, "routes");
    return Ok {};
}

Result<Ok> ModDelete::run (Transaction& t, const Args& a)
{
    for (auto ref : a.modulators)
    {
        const te::Modifier::Ptr modulator (t.project.modulator (ref.number));
        if (modulator == nullptr) return noSuch (ref);
        t.removed (ref);
        modulator->remove();
    }

    return Ok {};
}

void removeRoutesFrom (Transaction& t, te::Track& track)
{
    for (auto& m : modulation::modulatorsIn (t.project.edit()))
        if (auto* home = m->track(); home == &track || (home != nullptr && home->isAChildOf (track)))
            for (auto* parameter : te::getAllParametersBeingModifiedBy (t.project.edit(), *m)) removeRoute (*parameter, *m);
}

//==============================================================================
namespace
{
/** A text kept with the modulator, checked before it is set. */
template <class Check>
PropertyInfo dataProperty (std::string name, std::string doc, juce::Identifier id, Check check)
{
    return textProperty (Kind::modulator, std::move (name), std::move (doc),
        [id] (const Project& p, Ref ref) { auto* m = p.modulator (ref.number); return m != nullptr ? m->state[id].toString().toStdString() : std::string(); },
        [id, check] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            // Nothing is what a new one has.
            if (juce::String (text).trim().isEmpty())
            {
                t.project.modulator (ref.number)->state.removeProperty (id, &t.project.undo());
                return Ok {};
            }

            if (const auto result = check (text); ! result) return result.error();
            t.project.modulator (ref.number)->state.setProperty (id, juce::String (text), &t.project.undo());
            return Ok {};
        });
}

PropertyInfo sourceProperty()
{
    auto property = textProperty (Kind::modulator, "source", "Track whose sound or notes it follows; own for the track it is on",
        [] (const Project& p, Ref ref) -> std::string
        {
            const auto* m = p.modulator (ref.number);
            const auto source = m != nullptr ? te::EditItemID::fromProperty (m->state, te::IDs::source) : te::EditItemID();
            if (! source.isValid()) return "own";
            const auto* track = te::findTrackForID (p.edit(), source);
            return track != nullptr ? Ref { Kind::track, Project::numberOf (track->state) }.toString() : "none";
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& state = t.project.modulator (ref.number)->state;

            if (text == "own")
            {
                state.removeProperty (te::IDs::source, &t.project.undo());
                return checkForLoops (t.project);
            }

            const auto found = t.project.find (text, { Kind::track });
            if (! found) return found.error();
            auto* track = found->kind == Kind::track ? t.project.track (found->number) : nullptr;
            if (track == nullptr) return Error { "'" + text + "' is not a track" };
            state.setProperty (te::IDs::source, track->itemID.toVar(), &t.project.undo());
            return checkForLoops (t.project);
        });

    property.type = PropertyInfo::Type::object;
    return property;
}

/** What a type has that isn't a parameter. */
std::vector<PropertyInfo> otherProperties (Type type)
{
    std::vector<PropertyInfo> result;
    if (type != Type::macro && type != Type::random) result.push_back (sourceProperty());

    if (type == Type::lfo)
        result.push_back (dataProperty ("curve", "One cycle for the Custom shape: places from 0 to 1 and values from -1 to 1, such as '0=0 0.25=1~.5 0.5=0.3_ 0.75=0'", ids::modulatorCurve, modulation::parseCycle));

    if (type == Type::steps)
        result.push_back (dataProperty ("values", "Up to 64 values from -100 to 100, such as '100 0 50 -20'", ids::modulatorValues, modulation::parseSteps));

    return result;
}
}

std::vector<PropertyInfo> modulatorProperties (const Project& p, Ref ref)
{
    const auto* m = find (p, ref);
    if (m == nullptr) return {};
    auto result = otherProperties (m->type());
    for (auto& info : m->typeInfo().parameters) result.push_back (parameterProperty (Kind::modulator, info));
    return result;
}

std::string describeModulator (const Project& p, Ref ref)
{
    auto& m = *find (p, ref);
    auto text = ref.toString() + " " + std::string (m.typeInfo().id) + " on=" + channelOf (p, m).toString();
    if (m.state.hasProperty (ids::name)) text += " " + quoteText (p.nameOf (ref));

    for (auto& other : otherProperties (m.type()))
        if (const auto value = other.get (p, ref); ! value.empty() && value != "own") text += " " + other.name + "=" + quoteUnlessWord (value);

    int atDefault = 0;
    for (auto* parameter : m.parameters())
        if (parameter->getCurrentExplicitValue() == parameter->info.defaultValue && m.type() != Type::macro) ++atDefault;
        else text += " " + std::string (parameter->info.id) + "=" + quoteUnlessWord (parameterProperty (Kind::modulator, parameter->info).get (p, ref));

    if (atDefault > 0) text += " (" + std::to_string (atDefault) + " more at default)";
    std::string routes;

    for (auto& moved : movedBy (p, m))
        routes += (routes.empty() ? " > " : ", ") + moved.ref.toString() + "." + quoteUnlessWord (moved.property.name) + " " + printAmount (moved.property, *moved.assignment);

    return text + (routes.empty() ? " moves nothing" : routes);
}

std::string describeRoutesTo (const Project& p, Ref ref)
{
    std::vector<te::AutomatableParameter*> moved;
    te::AutomatableEditItem* owner = ref.kind == Kind::track || ref.kind == Kind::master ? p.volumeOf (ref) : p.parameterOwner (ref);
    if (owner == nullptr) return {};
    std::string text;

    for (auto* parameter : owner->getAutomatableParameters())
        if (parameter->hasActiveModifierAssignments())
            if (const auto name = nameOf (p, *parameter))
                for (auto& m : modulation::modulatorsOf (*parameter))
                    text += (text.empty() ? " moved: " : ", ") + quoteUnlessWord (name->property.name) + " by " + refOf (*m).toString() + " " + printAmount (name->property, *assignmentOf (*parameter, *m));

    return text;
}

std::string helpForModulation (const std::string& topic)
{
    if (topic == "modulation" || topic == "modulator" || topic == "modulators")
    {
        std::string text;
        for (auto& t : modulation::types()) text += std::string (t.id) + ": " + std::string (t.description) + "\n";
        return text + "help('lfo') lists the settings of one. Every modulator also has a name.\n"
               "m = mod.add(t1, lfo); mod.route(m, d2.cutoff, 40%) moves the cutoff by up to 40% of the knob around where it is set; to=4kHz sets how far by the value it reaches\n"
               "Several can move one value, and modulators can move each other: mod.route(m1, m2.length, 20%)\n"
               "mod.clear(m, d2.cutoff) lets go of one setting, mod.clear(m) of all, and mod.delete(m) deletes the modulator\n"
               "The macros of a preset reach to both sides: -10%..+30% is from 10% below the knob to 30% above it. mod.route(m, d2.cutoff, 30%, from=-10%) sets that\n"
               "read('m1') shows what one moves, read('modulators') shows all\n"
               "Values are worked out some hundred times a second. For movement faster than about 30 Hz, use a device's own LFO.";
    }

    const auto* type = modulation::findType (topic);
    if (type == nullptr) return {};
    auto text = topic + ": " + std::string (type->description);
    for (auto& p : otherProperties (type->type)) text += "\n  " + p.name + ": " + p.doc + ". Can't be moved";
    for (auto& info : type->parameters) text += "\n  " + helpForParameter (Kind::modulator, info, "moved");
    return text;
}

void addModulationCommands (Registry& r)
{
    r.add<ModAdd>();
    r.add<ModRoute>();
    r.add<ModClear>();
    r.add<ModDelete>();

    r.add (textProperty (Kind::modulator, "name", "Name of the modulator",
        [] (const Project& p, Ref ref) { return p.nameOf (ref); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            t.project.modulator (ref.number)->state.setProperty (ids::name, juce::String (juce::CharPointer_UTF8 (text.c_str())), &t.project.undo());
            return Ok {};
        }));
}
}
