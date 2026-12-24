#include "AutomationCommands.h"
#include "base/Text.h"
#include "commands/PluginCommands.h"
#include "commands/Properties.h"

namespace daw::commands
{
bool isStepped (const PropertyInfo& property, const te::AutomatableParameter& parameter)
{
    return property.type == PropertyInfo::Type::toggle || property.type == PropertyInfo::Type::choice || parameter.isDiscrete();
}

namespace
{
struct Target
{
    PropertyInfo property;
    te::AutomatableParameter::Ptr parameter;
    juce::UndoManager* undo;
};

Result<Target> targetFor (Transaction& t, const PropertyRef& value)
{
    const auto property = findProperty (t.project, value.ref, value.name);
    if (! property) return property.error();
    auto* parameter = parameterOf (t.project, value.ref, *property);
    if (parameter == nullptr) return Error { value.ref.toString() + "." + property->name + " can't be automated" };
    return Target { *property, parameter, &t.project.undo() };
}

notation::Ticks ticksAt (const Project& p, te::TimePosition time)
{
    return notation::fromBeats (p.edit().tempoSequence.toBeats (time).inBeats());
}

te::TimePosition timeAt (const Project& p, notation::Ticks ticks)
{
    return p.edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (ticks)));
}

/** Removes the points from one place up to another. */
void removePoints (const Project& p, const Target& target, notation::Ticks from, notation::Ticks end)
{
    auto& curve = target.parameter->getCurve();

    for (int i = curve.getNumPoints(); --i >= 0;)
        if (const auto at = ticksAt (p, curve.getPointTime (i)); at >= from && at < end)
            curve.removePoint (i, target.undo);
}

struct Range { notation::Ticks from = 0, end = std::numeric_limits<notation::Ticks>::max(); };

Range rangeOf (const Project& p, const std::optional<BarRange>& bars)
{
    if (! bars) return {};
    return { p.toTicks ({ bars->first }), p.toTicks ({ bars->end }) };
}
}

Result<Ok> AutomationSet::run (Transaction& t, const Args& a)
{
    const auto target = targetFor (t, a.value);
    if (! target) return target.error();
    const auto points = notation::parseCurve (a.curve);
    if (! points) return points.error();
    if (points->empty()) return Error { "the curve has no points; automation.clear removes one" };

    auto range = rangeOf (t.project, a.bars);
    std::vector<te::AutomationCurve::AutomationPoint> converted;
    const bool holds = isStepped (target->property, *target->parameter);

    for (auto& point : *points)
    {
        const auto ticks = t.project.toTicks (point.at);
        const auto place = "at " + notation::printPosition (point.at) + ": ";

        // A curve may end on the bar line, where it takes the place of what was there.
        if (ticks < range.from || ticks > range.end) return Error { place + "this is outside the bars" };
        if (a.bars && ticks == range.end) range.end = ticks + 1;

        const auto value = target->property.automation->read (*target->parameter, point.value);
        if (! value) return Error { place + value.error().message };
        converted.emplace_back (timeAt (t.project, ticks), *value, holds ? notation::hold : point.bend);
    }

    removePoints (t.project, *target, range.from, range.end);
    auto& curve = target->parameter->getCurve();
    for (auto& point : converted) curve.addPoint (point.time, point.value, point.curve, target->undo);
    t.changed (a.value.ref, target->property.name + std::string (automationSuffix));
    return Ok {};
}

Result<Ok> AutomationClear::run (Transaction& t, const Args& a)
{
    const auto target = targetFor (t, a.value);
    if (! target) return target.error();
    const auto range = rangeOf (t.project, a.bars);
    removePoints (t.project, *target, range.from, range.end);
    t.changed (a.value.ref, target->property.name + std::string (automationSuffix));
    return Ok {};
}

Result<Ok> AutomationDraw::run (Transaction& t, const Args& a)
{
    const auto target = targetFor (t, a.value);
    if (! target) return target.error();
    auto& curve = target->parameter->getCurve();
    const auto& scale = target->parameter->valueRange;
    const bool holds = isStepped (target->property, *target->parameter);

    removePoints (t.project, *target, 0, std::numeric_limits<notation::Ticks>::max());
    for (auto& p : a.points)
        curve.addPoint (timeAt (t.project, p.at), scale.snapToLegalValue (scale.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, p.level))), holds ? notation::hold : p.bend, target->undo);

    t.changed (a.value.ref, target->property.name + std::string (automationSuffix));
    return Ok {};
}

std::vector<AutomationPoint> automationPoints (const Project& p, te::AutomatableParameter& parameter)
{
    const auto& curve = parameter.getCurve();
    const auto& scale = parameter.valueRange;
    std::vector<AutomationPoint> points;
    points.reserve ((std::size_t) curve.getNumPoints());

    for (int i = 0; i < curve.getNumPoints(); ++i)
        points.push_back ({ ticksAt (p, curve.getPointTime (i)), scale.convertTo0to1 (scale.getRange().clipValue (curve.getPointValue (i))), curve.getPointCurve (i) });

    return points;
}

//==============================================================================
std::vector<notation::CurvePoint> curveOf (const Project& p, Ref ref, const PropertyInfo& property)
{
    std::vector<notation::CurvePoint> points;

    if (auto* parameter = parameterOf (p, ref, property))
    {
        const auto& curve = parameter->getCurve();
        const bool holds = isStepped (property, *parameter);

        for (int i = 0; i < curve.getNumPoints(); ++i)
            points.push_back ({ p.toPosition (ticksAt (p, curve.getPointTime (i))), property.automation->print (*parameter, curve.getPointValue (i)),
                                holds ? 0.0f : curve.getPointCurve (i) });
    }

    return points;
}

std::vector<PropertyInfo> automatedProperties (const Project& p, Ref ref)
{
    std::vector<PropertyInfo> result;

    if (const auto* plugin = ref.kind == Kind::device ? dynamic_cast<const te::ExternalPlugin*> (p.device (ref.number)) : nullptr)
    {
        for (auto* parameter : plugin->getAutomatableParameters())
            if (parameter->hasAutomationPoints())
                if (auto property = findPluginProperty (*plugin, parameter->paramID.toStdString())) result.push_back (std::move (*property));
    }

    for (auto& property : propertiesOf (p, ref))
        if (auto* parameter = parameterOf (p, ref, property); parameter != nullptr && parameter->hasAutomationPoints())
            result.push_back (std::move (property));

    return result;
}

std::string describeAutomation (const Project& p, Ref ref)
{
    std::string text;

    for (auto& property : automatedProperties (p, ref))
        text += (text.empty() ? "" : "\n") + ref.toString() + "." + quoteUnlessWord (property.name) + " " + notation::printCurve (curveOf (p, ref, property));

    if (ref.kind == Kind::track || ref.kind == Kind::master)
    {
        std::vector<te::Plugin*> devices = p.devicesOn (ref);
        for (auto* send : p.sendsOn (ref)) devices.push_back (send);

        const auto add = [&] (Ref part)
        {
            if (const auto more = describeAutomation (p, part); ! more.empty()) text += (text.empty() ? "" : "\n") + more;
        };

        for (auto* device : devices) add ({ Kind::device, Project::numberOf (device->state) });
        for (auto* m : p.modulatorsOn (ref)) add ({ Kind::modulator, Project::numberOf (m->state) });
    }

    return text;
}

void addAutomationCommands (Registry& r)
{
    r.add<AutomationSet>();
    r.add<AutomationClear>();
    r.add<AutomationCopy>();
}
}
