#include "Automation.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "modulation/Modulator.h"
#include "ui/devices/ParameterText.h"
#include "ui/support/Selection.h"
#include "ui/theme/Text.h"
#include <algorithm>

namespace daw::ui
{
namespace
{
const juce::String minusSign { juce::CharPointer_UTF8 ("\xe2\x88\x92") };
constexpr int longestList = 60;     // a plugin can have thousands of parameters

Ref refOf (int channel)                         { return channel == masterChannel ? Ref { Kind::master, 0 } : Ref { Kind::track, channel }; }
Ref refOf (const te::Plugin& plugin)            { return { Kind::device, Project::numberOf (plugin.state) }; }
juce::String fromUtf8 (std::string_view text)   { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

bool hasCurve (const te::Plugin& plugin)
{
    const auto parameters = plugin.getAutomatableParameters();
    return std::any_of (parameters.begin(), parameters.end(), [] (auto* p) { return p->hasAutomationPoints(); });
}

juce::String sendName (const Project& p, const te::AuxSendPlugin& send)
{
    return "Send to " + fromUtf8 (p.nameOf ({ Kind::track, Project::targetOf (send) }));
}

/** What the value is called next to the name of its device. */
juce::String valueName (const te::Plugin& plugin, const std::string& property)
{
    if (property == "active") return "On or off";
    if (dynamic_cast<const te::ExternalPlugin*> (&plugin) != nullptr) return fromUtf8 (property);
    const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (&plugin);
    const te::AutomatableParameter* parameter = builtIn != nullptr ? builtIn->parameter (property) : plugin.getAutomatableParameterByID (fromUtf8 (property)).get();
    return parameter != nullptr ? parameter->getParameterName() : fromUtf8 (property);
}
}

juce::String automationName (const Project& project, const AutomationKey& key)
{
    if (key.ref.kind == Kind::track || key.ref.kind == Kind::master) return key.property == "vol" ? juce::String ("Level") : key.property == "pan" ? juce::String ("Pan") : fromUtf8 (key.property);

    if (key.ref.kind == Kind::modulator)
    {
        const auto* modulator = dynamic_cast<const modulation::Modulator*> (project.modulator (key.ref.number));
        if (modulator == nullptr) return fromUtf8 (key.property);

        // A macro is its value. Of anything else it is one setting among several.
        const auto* parameter = modulator->getAutomatableParameterByID (fromUtf8 (key.property)).get();
        return modulator->type() == modulation::Type::macro || parameter == nullptr ? modulator->getName() : modulator->getName() + ", " + parameter->getParameterName();
    }

    const auto* plugin = project.device (key.ref.number);
    if (plugin == nullptr) return fromUtf8 (key.property);
    if (const auto* send = dynamic_cast<const te::AuxSendPlugin*> (plugin); send != nullptr && key.property == "level") return sendName (project, *send);
    return plugin->getName() + ", " + valueName (*plugin, key.property);
}

std::vector<AutomationItem> readAutomation (const Project& project, int channel)
{
    std::vector<AutomationItem> items;

    const auto add = [&] (Ref ref)
    {
        for (auto& property : commands::automatedProperties (project, ref))
            if (auto* parameter = commands::parameterOf (project, ref, property))
            {
                AutomationKey key { ref, property.name };
                auto name = automationName (project, key);
                items.push_back ({ std::move (key), channel, std::move (name), commands::automationPoints (project, *parameter) });
            }
    };

    const auto ref = refOf (channel);
    if (const auto* fader = project.volumeOf (ref); fader != nullptr && hasCurve (*fader)) add (ref);
    for (const auto* send : project.sendsOn (ref))     if (hasCurve (*send)) add (refOf (*send));
    for (const auto* device : project.devicesOn (ref)) if (hasCurve (*device)) add (refOf (*device));
    return items;
}

AutomationChoices automationChoices (const Project& project, int channel)
{
    AutomationChoices result;
    const auto ref = refOf (channel);
    const auto choice = [&] (Ref r, const char* property)
    {
        AutomationKey key { r, property };
        auto name = automationName (project, key);
        return AutomationChoices::Choice { std::move (key), std::move (name) };
    };

    result.channel = { choice (ref, "vol"), choice (ref, "pan") };
    for (const auto* send : project.sendsOn (ref)) result.channel.push_back (choice (refOf (*send), "level"));

    for (const auto* plugin : project.devicesOn (ref))
    {
        AutomationChoices::Device device { plugin->getName(), {} };
        const auto r = refOf (*plugin);

        if (const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (plugin))
        {
            for (auto* p : builtIn->parameters())
                if (p->info.automatable && p != builtIn->bypassParameter() && ! commands::isRepeat (p->info.id))
                    device.values.push_back ({ { r, std::string (p->info.id) }, fromUtf8 (p->info.name) });
        }
        else
        {
            const auto* external = dynamic_cast<const te::ExternalPlugin*> (plugin);

            for (auto* p : plugin->getAutomatableParameters())
            {
                // The engine's own two for how much of the plugin is heard are not the plugin's.
                if (external != nullptr && (p == external->dryGain.get() || p == external->wetGain.get())) continue;
                if ((int) device.values.size() == longestList) break;
                device.values.push_back ({ { r, p->getParameterName().toStdString() }, p->getParameterName() });
            }
        }

        device.values.push_back ({ { r, "active" }, "On or off" });
        result.devices.push_back (std::move (device));
    }

    return result;
}

//==============================================================================
std::optional<AutomatedValue> AutomatedValue::find (const Project& project, const AutomationKey& key)
{
    if (! project.exists (key.ref)) return {};
    auto property = commands::findProperty (project, key.ref, key.property);
    if (! property) return {};
    auto* parameter = commands::parameterOf (project, key.ref, *property);
    if (parameter == nullptr) return {};

    AutomatedValue value;
    value.stepped = commands::isStepped (*property, *parameter);
    value.property = std::move (*property);
    value.parameter = parameter;
    return value;
}

/** The table entry of a built-in device's parameter. Whether it is on has its own property. */
const dsp::ParameterInfo* AutomatedValue::info() const
{
    const auto* p = dynamic_cast<const devices::DeviceParameter*> (parameter.get());
    return p != nullptr && p->info.id == property.name ? &p->info : nullptr;
}

juce::String AutomatedValue::textFor (float level) const
{
    const auto& scale = parameter->valueRange;
    const float value = scale.snapToLegalValue (scale.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, level)));
    if (const auto* known = info()) return parameterText (*known, value);

    // As the mixer writes them.
    const auto text = property.automation->print (*parameter, value);
    if (property.unit == commands::Unit::decibels) return decibelText (commands::faderDecibels (value)) + " dB";
    if (property.name == "pan") return ValueSpec::pan ({}).print (juce::String (text).getDoubleValue());
    return fromUtf8 (text);
}

Result<float> AutomatedValue::levelFor (const juce::String& text) const
{
    auto typed = text.trim();
    if (const auto number = property.name == "pan" ? ValueSpec::pan ({}).read (typed) : std::nullopt)
        typed = juce::String (*number);
    else if (const auto* known = info())
    {
        const auto read = parameterSpec (*known, {}).read (typed.replace (minusSign, "-"));
        if (read && known->choices.empty()) typed = juce::String (*read, 6);
    }
    else if (property.unit == commands::Unit::decibels) typed = typed.replace (minusSign, "-").removeCharacters (" ");

    const auto value = property.automation->read (*parameter, typed.toStdString());
    if (! value) return value.error();
    return parameter->valueRange.convertTo0to1 (parameter->valueRange.getRange().clipValue (*value));
}

float AutomatedValue::level() const     { return parameter->getCurrentNormalisedValue(); }

//==============================================================================
float levelBetween (const AutomationPoint& a, const AutomationPoint& b, double x)
{
    const auto bend = (double) a.bend;
    if (x <= 0.0 || bend >= 1.0 || a.level == b.level) return x < 1.0 ? a.level : b.level;
    if (x >= 1.0) return b.level;
    if (bend == 0.0) return a.level + (float) x * (b.level - a.level);

    // The engine's own shapes. Beyond half way they also stay flat for a part of the time.
    te::core::BezierEnds ends { 0.0, a.level, 1.0, b.level };
    if (std::abs (bend) > 0.5) ends = te::core::getBezierEnds (0.0, a.level, 1.0, b.level, bend);
    if (x <= ends.x1) return bend > 0.0 ? a.level : (float) ends.y1;
    if (x >= ends.x2) return b.level;

    const auto [middle, height] = te::core::getBezierPoint (0.0, a.level, 1.0, b.level, juce::jlimit (-1.0, 1.0, bend * 2.0));
    return (float) te::core::getBezierYFromX (x, ends.x1, ends.y1, middle, height, ends.x2, ends.y2);
}

float levelAt (const std::vector<AutomationPoint>& points, Ticks at)
{
    if (points.empty()) return 0.0f;
    const auto after = std::upper_bound (points.begin(), points.end(), at, [] (Ticks t, auto& p) { return t < p.at; });
    if (after == points.begin()) return points.front().level;
    if (after == points.end())   return points.back().level;
    const auto& before = *std::prev (after);
    return levelBetween (before, *after, (double) (at - before.at) / (double) (after->at - before.at));
}
}
